// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {PanelOffset} from 'src/frontend/panel';

import {assertExists} from '../../base/logging';
import {BasicAsyncTrack} from '../../common/basic_track';
import {colorForString} from '../../common/colorizer';
import {LONG, NUM, STR} from '../../common/query_result';
import {duration, time} from '../../common/time';
import {LIMIT, TrackData} from '../../common/track_data';
import {checkerboardExcept} from '../../frontend/checkerboard';
import {globals} from '../../frontend/globals';
import {
  EngineProxy,
  Plugin,
  PluginContext,
  PluginInfo,
  TracePluginContext,
  TrackContext,
} from '../../public';

function identity(): number[] {
  return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
}

function makeScreenSpaceTransform(gl: WebGL2RenderingContext): number[] {
  const matrix = identity();

  // Scale by half the width and height
  matrix[0] /= gl.canvas.width / 2;
  matrix[5] /= -gl.canvas.height / 2;  // Invert Y

  const dpr = window.devicePixelRatio;
  matrix[0] *= dpr;
  matrix[5] *= dpr;

  // Translate
  matrix[12] -= 1.0;
  matrix[13] += 1.0;

  return matrix;
}

// This transform goes from [time, 0] -> [px, px]
function makeTimeTransform(offset: PanelOffset, timeOffset: number): number[] {
  const matrix = identity();

  const {
    visibleTimeScale,
  } = globals.frontendLocalState;

  const nanosPerPx = visibleTimeScale.nanosPerPx;
  const timeOffsetInPx = timeOffset / nanosPerPx;

  matrix[0] = 1.0 / nanosPerPx;
  // matrix[4] *= 1;

  // Translate in pixels
  matrix[12] = 250 + timeOffsetInPx;
  matrix[13] = offset.y + MARGIN + DIAMOND_HEIGHT / 2;

  return matrix;
}


export interface Data extends TrackData {
  timestamps: Float32Array;
  names: string[];
}

export interface Config {
  cpu?: number;
}

function compileShader(
    gl: WebGL2RenderingContext, source: string, type: number): WebGLShader|
    undefined {
  const shader = gl.createShader(type);
  if (shader) {
    gl.shaderSource(shader, source);
    gl.compileShader(shader);

    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
      console.error(
          'An error occurred compiling the shaders:',
          gl.getShaderInfoLog(shader));
      gl.deleteShader(shader);
      return undefined;
    }

    return shader;
  } else {
    return undefined;
  }
}

function createDiamondTexture(size: number) {
  const canvasTexture = document.createElement('canvas');
  const dpr = window.devicePixelRatio;
  canvasTexture.width = size * dpr;
  canvasTexture.height = size * dpr;
  const ctx = assertExists(canvasTexture.getContext('2d'));
  ctx.scale(dpr, dpr);
  ctx.beginPath();
  ctx.moveTo(size / 2, 0);
  ctx.lineTo(size, size / 2);
  ctx.lineTo(size / 2, size);
  ctx.lineTo(0, size / 2);
  ctx.lineTo(size / 2, 0);
  ctx.closePath();
  ctx.fill();

  return canvasTexture;
}

export const FTRACE_RAW_TRACK_KIND = 'FtraceRawTrack';

const MARGIN = 2;
const DIAMOND_HEIGHT = 18;
const TRACK_HEIGHT = (DIAMOND_HEIGHT) + (2 * MARGIN);

// Vertex shader program
const vsSource = `
  attribute float aVert;
  attribute vec3 aColor;
  varying vec3 vColor;
  uniform mat4 uScreenSpaceTF;
  uniform mat4 uTF;
  uniform float uPointSize;
  void main(void) {
    gl_Position = uScreenSpaceTF * uTF * vec4(aVert, .0, .0, 1.0);
    gl_PointSize = uPointSize;
    vColor = aColor;
  }
`;

// Fragment shader program
const fsSource = `
  precision mediump float;  // Set precision
  varying vec3 vColor;
  uniform sampler2D u_texture;
  void main(void) {
    // gl_FragColor = vec4(vColor, 1.0);
    vec4 texColor = texture2D(u_texture, gl_PointCoord);
    
    // Multiply the RGB channels of the texture color with the tint color
    gl_FragColor = vec4(vColor, texColor.a);
  }
`;

// HSL to RGB 0.0-1.0
function hslToRgb(h: number, s: number, l: number) {
  function hue2rgb(p: number, q: number, t: number) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1 / 6) return p + (q - p) * 6 * t;
    if (t < 1 / 2) return q;
    if (t < 2 / 3) return p + (q - p) * (2 / 3 - t) * 6;
    return p;
  }

  if (s === 0) {
    return [l, l, l];  // achromatic
  } else {
    const q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    const p = 2 * l - q;
    const r = hue2rgb(p, q, h + 1 / 3);
    const g = hue2rgb(p, q, h);
    const b = hue2rgb(p, q, h - 1 / 3);
    return [r, g, b];
  }
}

interface GLThings {
  shaderProgram: WebGLProgram;
  vertexBuffer: WebGLBuffer;
  colorBuffer: WebGLBuffer;
  diamondTex: WebGLTexture;
}

class FtraceRawTrack extends BasicAsyncTrack<Data> {
  private initialized = false;
  private glThings?: GLThings;

  constructor(private engine: EngineProxy, private cpu: number) {
    super();
  }

  getHeight(): number {
    return TRACK_HEIGHT;
  }

  onCreate(ctx: TrackContext): void {
    console.log('Create', ctx);
  }

  private initializeGLStuff(gl: WebGL2RenderingContext): GLThings {
    // Initialize program
    const vertexShader =
        assertExists(compileShader(gl, vsSource, gl.VERTEX_SHADER));
    const fragmentShader =
        assertExists(compileShader(gl, fsSource, gl.FRAGMENT_SHADER));
    const shaderProgram = assertExists(gl.createProgram());

    gl.attachShader(shaderProgram, vertexShader);
    gl.attachShader(shaderProgram, fragmentShader);
    gl.linkProgram(shaderProgram);

    if (!gl.getProgramParameter(shaderProgram, gl.LINK_STATUS)) {
      console.error(
          'Unable to initialize the shader program:',
          gl.getProgramInfoLog(shaderProgram));
    }

    // Bind buffer
    const vertexBuffer = assertExists(gl.createBuffer());
    const colorBuffer = assertExists(gl.createBuffer());

    const canvasTexture = createDiamondTexture(DIAMOND_HEIGHT);
    const diamondTex = assertExists(gl.createTexture());

    gl.bindTexture(gl.TEXTURE_2D, diamondTex);
    gl.texImage2D(
        gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, canvasTexture);

    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);

    return {
      vertexBuffer,
      shaderProgram,
      colorBuffer,
      diamondTex,
    };
  }

  async onBoundsChange(
      ctx: TrackContext, start: time, end: time,
      resolution: duration): Promise<Data> {
    const gl = assertExists(ctx.ctxGl);
    if (!this.initialized) {
      this.glThings = this.initializeGLStuff(gl);
      this.initialized = true;
    }
    const excludeList = Array.from(globals.state.ftraceFilter.excludedNames);
    const excludeListSql = excludeList.map((s) => `'${s}'`).join(',');
    const cpuFilter = this.cpu === undefined ? '' : `and cpu = ${this.cpu}`;

    const queryRes = await this.engine.query(`
      select
        cast(ts / ${resolution} as integer) * ${resolution} as tsQuant,
        type,
        name
      from ftrace_event
      where
        name not in (${excludeListSql}) and
        ts >= ${start} and ts <= ${end} ${cpuFilter}
      group by tsQuant
      order by tsQuant limit ${LIMIT};`);

    const rowCount = queryRes.numRows();
    const result: Data = {
      start,
      end,
      resolution,
      length: rowCount,
      timestamps: new Float32Array(rowCount),
      names: [],
    };

    const it = queryRes.iter(
        {tsQuant: LONG, type: STR, name: STR},
    );

    const colors = new Float32Array(rowCount * 3);

    for (let row = 0; it.valid(); it.next(), row++) {
      result.timestamps[row] = Number(it.tsQuant - start);
      // result.names[row] = it.name;
      const color = colorForString(it.name);
      const h = color.h;
      const s = Math.max(color.s - 20, 0);
      const l = Math.min(color.l + 10, 60);
      const [r, g, b] = hslToRgb(h / 360, s / 100, l / 100);
      colors[3 * row + 0] = r;
      colors[3 * row + 1] = g;
      colors[3 * row + 2] = b;
    }

    // Load up OpenGL with our vertex data - literally a list of timestamps
    if (this.glThings) {
      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.vertexBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, result.timestamps, gl.DYNAMIC_DRAW);

      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.colorBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, colors, gl.DYNAMIC_DRAW);
    }
    return result;
  }

  renderCanvas(ctx: TrackContext): void {
    const {ctxGl: gl, ctx2d, offset} = ctx;
    if (!gl || !offset) return;

    const data = this.data;
    if (data === undefined) return;  // Can't possibly draw anything.

    const {
      visibleTimeScale,
      windowSpan,
    } = globals.frontendLocalState;

    const dataStartPx = visibleTimeScale.timeToPx(data.start);
    const dataEndPx = visibleTimeScale.timeToPx(data.end);
    const visibleStartPx = windowSpan.start;
    const visibleEndPx = windowSpan.end;

    checkerboardExcept(
        ctx2d,
        this.getHeight(),
        visibleStartPx,
        visibleEndPx,
        dataStartPx,
        dataEndPx);

    if (this.glThings) {
      const {
        shaderProgram,
        colorBuffer,
        diamondTex,
        vertexBuffer,
      } = this.glThings;

      gl.useProgram(shaderProgram);

      // Create the screen space transform matrix
      const tfSS = makeScreenSpaceTransform(gl);
      const tfSSLoc = gl.getUniformLocation(shaderProgram, 'uScreenSpaceTF');
      gl.uniformMatrix4fv(tfSSLoc, false, tfSS);

      const pointSize = window.devicePixelRatio * DIAMOND_HEIGHT;
      const pointSizeLoc = gl.getUniformLocation(shaderProgram, 'uPointSize');
      gl.uniform1f(pointSizeLoc, pointSize);

      const windowStart = visibleTimeScale.timeSpan.start;
      const relativeWindowStart = windowStart.subTime(data.start);
      const timeOffset = -relativeWindowStart.nanos;

      // Create the transform between time, 0 and screen space coords in pixels
      const tf = makeTimeTransform(offset, timeOffset);
      const tfLoc = gl.getUniformLocation(shaderProgram, 'uTF');
      gl.uniformMatrix4fv(tfLoc, false, tf);

      const timeAttribLoc = gl.getAttribLocation(shaderProgram, 'aVert');
      gl.enableVertexAttribArray(timeAttribLoc);
      gl.bindBuffer(gl.ARRAY_BUFFER, vertexBuffer);
      gl.vertexAttribPointer(timeAttribLoc, 1, gl.FLOAT, false, 0, 0);

      const colorLocation = gl.getAttribLocation(shaderProgram, 'aColor');
      gl.enableVertexAttribArray(colorLocation);
      gl.bindBuffer(gl.ARRAY_BUFFER, colorBuffer);
      gl.vertexAttribPointer(colorLocation, 3, gl.FLOAT, false, 0, 0);

      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D, diamondTex);
      gl.uniform1i(gl.getUniformLocation(shaderProgram, 'u_texture'), 0);

      gl.drawArrays(gl.POINTS, 0, data.timestamps.length);
    }
  }
}

class FtraceRawPlugin implements Plugin {
  onActivate(_: PluginContext) {}

  async onTraceLoad(ctx: TracePluginContext): Promise<void> {
    const cpus = await this.lookupCpuCores(ctx.engine);
    for (const cpuNum of cpus) {
      const uri = `perfetto.FtraceRaw#cpu${cpuNum}`;

      ctx.addTrack({
        uri,
        displayName: `Ftrace Track for CPU ${cpuNum}`,
        trackFactory: () => {
          return new FtraceRawTrack(ctx.engine, cpuNum);
        },
      });
    }
  }

  private async lookupCpuCores(engine: EngineProxy): Promise<number[]> {
    const query = 'select distinct cpu from ftrace_event';

    const result = await engine.query(query);
    const it = result.iter({cpu: NUM});

    const cpuCores: number[] = [];

    for (; it.valid(); it.next()) {
      cpuCores.push(it.cpu);
    }

    return cpuCores;
  }
}

export const plugin: PluginInfo = {
  pluginId: 'perfetto.FtraceRaw',
  plugin: FtraceRawPlugin,
};
