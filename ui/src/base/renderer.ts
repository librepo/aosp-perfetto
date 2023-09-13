import {assertExists} from './logging';

export interface Vector2D {
  x: number;
  y: number;
}

export interface Object2D {
  position: Vector2D;
  scale: Vector2D;
  readonly children: Object2D[];
  addChild(object: Object2D): void;
  removeChild(object: Object2D): void;
  clear(): void;
  draw(ctx: RenderContext): void;
}

export interface RenderContext {
  offset?: Vector2D;
  scale?: Vector2D;

  ctx2d: CanvasRenderingContext2D;
  gl?: WebGL2RenderingContext;
}

interface GLThings {
  shaderProgram: WebGLProgram;
  vertexBuffer: WebGLBuffer;
  colorBuffer: WebGLBuffer;
  diamondTex: WebGLTexture;
  vertexArray: WebGLVertexArrayObject;
}

// Vertex shader program
const vsSource = `#version 300 es
  in float aVert;
  in vec3 aColor;

  out vec3 vColor;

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
const fsSource = `#version 300 es
  precision highp float;
  in vec3 vColor;
  out vec4 fragColor;
  uniform sampler2D uTexture;

  void main(void) {
    vec4 texColor = texture(uTexture, gl_PointCoord);
    fragColor = vec4(vColor, texColor.a);
  }
`;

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
function makeTransform(
    obj: Object2D,
    offset: Vector2D = {
      x: 0,
      y: 0,
    },
    scale: Vector2D = {
      x: 1,
      y: 1,
    },
    ): number[] {
  const matrix = identity();

  // Calc the new composite offset & scale
  const position = {
    x: offset.x + scale.x * obj.position.x,
    y: offset.y + scale.y * obj.position.y,
  };

  const newScale = {
    x: scale.x * obj.scale.x,
    y: scale.y * obj.scale.y,
  };

  matrix[0] = newScale.x;
  matrix[5] = newScale.y;

  // Translate in pixels
  matrix[12] = position.x;
  matrix[13] = position.y;

  return matrix;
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

export class DiamondArray implements Object2D {
  position: Vector2D = {x: 0, y: 0};
  scale: Vector2D = {x: 1.0, y: 1.0};
  diamondSize: number = 16;
  positions = new Float32Array();
  colors = new Uint8Array();
  needsUpdate: boolean = true;

  private initialized = false;
  private glThings?: GLThings;

  private initializeGLStuff(gl: WebGL2RenderingContext): GLThings {
    console.log('Initializing GL stuff');

    // Initialize program
    const vertexShader =
        assertExists(compileShader(gl, vsSource, gl.VERTEX_SHADER));
    const fragmentShader =
        assertExists(compileShader(gl, fsSource, gl.FRAGMENT_SHADER));
    const shaderProgram = assertExists(gl.createProgram());

    gl.attachShader(shaderProgram, vertexShader);
    gl.attachShader(shaderProgram, fragmentShader);
    gl.linkProgram(shaderProgram);

    gl.deleteShader(fragmentShader);
    gl.deleteShader(vertexShader);

    if (!gl.getProgramParameter(shaderProgram, gl.LINK_STATUS)) {
      console.error(
          'Unable to initialize the shader program:',
          gl.getProgramInfoLog(shaderProgram));
    }

    const vertexArray = assertExists(gl.createVertexArray());
    gl.bindVertexArray(vertexArray);

    // Bind buffer
    const vertexBuffer = assertExists(gl.createBuffer());
    const colorBuffer = assertExists(gl.createBuffer());

    // TODO(stevegolton): Will need to be recreated if the diamondSize changes
    const canvasTexture = createDiamondTexture(this.diamondSize);
    const diamondTex = assertExists(gl.createTexture());

    gl.bindTexture(gl.TEXTURE_2D, diamondTex);
    gl.texImage2D(
        gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, canvasTexture);

    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);

    const timeAttribLoc = gl.getAttribLocation(shaderProgram, 'aVert');
    gl.enableVertexAttribArray(timeAttribLoc);
    gl.bindBuffer(gl.ARRAY_BUFFER, vertexBuffer);
    gl.vertexAttribPointer(timeAttribLoc, 1, gl.FLOAT, false, 0, 0);
    gl.vertexAttribDivisor(timeAttribLoc, 0);

    const colorLocation = gl.getAttribLocation(shaderProgram, 'aColor');
    gl.enableVertexAttribArray(colorLocation);
    gl.bindBuffer(gl.ARRAY_BUFFER, colorBuffer);
    gl.vertexAttribPointer(colorLocation, 3, gl.UNSIGNED_BYTE, true, 0, 0);
    gl.vertexAttribDivisor(colorLocation, 0);

    return {
      vertexBuffer,
      shaderProgram,
      colorBuffer,
      diamondTex,
      vertexArray,
    };
  }

  get children(): Object2D[] {
    throw new Error('Not supported');
  }

  addChild(_object: Object2D): void {
    throw new Error('Not supported');
  }

  removeChild(_object: Object2D): void {
    throw new Error('Not supported');
  }

  clear(): void {}

  draw(ctx: RenderContext): void {
    const {gl, offset, scale} = ctx;
    if (!gl) return;

    if (!this.initialized) {
      this.glThings = this.initializeGLStuff(gl);
      this.initialized = true;
    }

    if (!this.glThings) return;

    if (this.needsUpdate) {
      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.vertexBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, this.positions, gl.DYNAMIC_DRAW);

      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.colorBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, this.colors, gl.DYNAMIC_DRAW);

      this.needsUpdate = false;
    }

    const {
      shaderProgram,
      diamondTex,
      vertexArray,
    } = this.glThings;

    gl.useProgram(shaderProgram);
    gl.bindVertexArray(vertexArray);

    // Create the screen space transform matrix
    const tfSS = makeScreenSpaceTransform(gl);
    const tfSSLoc = gl.getUniformLocation(shaderProgram, 'uScreenSpaceTF');
    gl.uniformMatrix4fv(tfSSLoc, false, tfSS);

    const pointSize = window.devicePixelRatio * this.diamondSize;
    const pointSizeLoc = gl.getUniformLocation(shaderProgram, 'uPointSize');
    gl.uniform1f(pointSizeLoc, pointSize);

    // Create the transform between time, 0 and screen space coords in pixels
    const tf = makeTransform(this, offset, scale);
    const tfLoc = gl.getUniformLocation(shaderProgram, 'uTF');
    gl.uniformMatrix4fv(tfLoc, false, tf);

    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, diamondTex);
    gl.uniform1i(gl.getUniformLocation(shaderProgram, 'uTexture'), 0);

    gl.drawArrays(gl.POINTS, 0, this.positions.length);
  }
}

export class Group2D implements Object2D {
  private _children: Object2D[] = [];
  position: Vector2D = {x: 0, y: 0};
  scale: Vector2D = {x: 1.0, y: 1.0};

  addChild(object: Object2D): void {
    this._children.push(object);
  }

  removeChild(_object: Object2D): void {
    throw new Error('Not implemented');
  }

  clear(): void {
    this._children = [];
  }

  get children(): Object2D[] {
    return this._children;
  }

  draw(ctx: RenderContext): void {
    const {
      offset = {x: 0, y: 0},
      scale = {x: 1, y: 1},
    } = ctx;

    // Calc the new composite offset
    const newOffset = {
      x: offset.x + scale.x * this.position.x,
      y: offset.y + scale.y * this.position.y,
    };

    const newScale = {
      x: scale.x * this.scale.x,
      y: scale.y * this.scale.y,
    };

    // Draw all children
    for (const child of this.children) {
      child.draw({...ctx, offset: newOffset, scale: newScale});
    }
  }
}

interface SliceGLThings {
  shaderProgram: WebGLProgram;
  vertexBuffer: WebGLBuffer;
  colorBuffer: WebGLBuffer;
  positionBuffer: WebGLBuffer;
  utidsAndPidsBuffer: WebGLBuffer;
  vertexArray: WebGLVertexArrayObject;
  uScreenSpaceTF: WebGLUniformLocation;
  uTF: WebGLUniformLocation;
  uHoveredPid: WebGLUniformLocation;
  uHoveredUtid: WebGLUniformLocation;
}

export class SliceMatrix implements Object2D {
  position: Vector2D = {x: 0, y: 0};
  scale: Vector2D = {x: 1.0, y: 1.0};

  dirtyBuffers = true;

  positions = new Float32Array();
  colors = new Uint8Array();
  utidsAndPids = new Int16Array();
  hoveredPid: number = 0;
  hoveredUtid: number = 0;

  private initialized = false;
  private glThings?: SliceGLThings;

  // Vertex shader program
  private vsSource = `#version 300 es

    in vec2 aUnitSqVert;
    in vec2 aOffset;
    in vec2 aScale;
    in vec3 aColor;
    in int aUtid;
    in int aPid;

    out vec3 vColor;

    uniform mat4 uScreenSpaceTF;
    uniform mat4 uTF;
    uniform int uHoveredPid;
    uniform int uHoveredUtid;

    void main(void) {
      vec2 v = vec2(aUnitSqVert.x * aScale.x, aUnitSqVert.y * aScale.y) + aOffset;
      gl_Position = uScreenSpaceTF * uTF * vec4(v, 0.0, 1.0);

      bool isHovering = uHoveredUtid != -1;
      bool isThreadHovered = uHoveredUtid == aUtid;
      bool isProcessHovered = uHoveredPid == aPid;

      if (isHovering && !isThreadHovered) {
        if (!isProcessHovered) {
          // color.l = 90;
          // color.s = 0;
          vColor = vec3(.9, .9, .9);
        } else {
          // color.l = Math.min(color.l + 30, 80);
          // color.s -= 20;
          vColor = vec3(0.0, 1.0, 0.0);
          // TODO - make this color look right!
        }
      } else {
        vColor = aColor;
      }
    }
  `;

  // Fragment shader program
  private fsSource = `#version 300 es
    precision highp float;

    in vec3 vColor;
    out vec4 outColor;

    void main(void) {
      outColor = vec4(vColor, 1.0);
    }
  `;

  // 4 vertices of a unit square
  private unitSquareVerts = new Float32Array([
    0, 0,
    0, 1,
    1, 0,
    1, 1,
  ]);

  private initializeGLStuff(gl: WebGL2RenderingContext): SliceGLThings {
    console.log('Initializing GL stuff');
    // Initialize program
    const vertexShader =
        assertExists(compileShader(gl, this.vsSource, gl.VERTEX_SHADER));
    const fragmentShader =
        assertExists(compileShader(gl, this.fsSource, gl.FRAGMENT_SHADER));
    const shaderProgram = assertExists(gl.createProgram());

    gl.attachShader(shaderProgram, vertexShader);
    gl.attachShader(shaderProgram, fragmentShader);
    gl.linkProgram(shaderProgram);

    gl.deleteShader(vertexShader);
    gl.deleteShader(fragmentShader);

    if (!gl.getProgramParameter(shaderProgram, gl.LINK_STATUS)) {
      console.error(
          'Unable to initialize the shader program:',
          gl.getProgramInfoLog(shaderProgram));
    }

    const vertexArray = assertExists(gl.createVertexArray());
    gl.bindVertexArray(vertexArray);

    // Create buffers
    const vertexBuffer = assertExists(gl.createBuffer());
    const colorBuffer = assertExists(gl.createBuffer());
    const positionBuffer = assertExists(gl.createBuffer());
    const utidsAndPidsBuffer = assertExists(gl.createBuffer());

    gl.bindBuffer(gl.ARRAY_BUFFER, vertexBuffer);
    gl.bufferData(gl.ARRAY_BUFFER, this.unitSquareVerts, gl.STATIC_DRAW);

    const aColor = gl.getAttribLocation(shaderProgram, 'aColor');
    const aUnitSqVert = gl.getAttribLocation(shaderProgram, 'aUnitSqVert');
    const aOffset = gl.getAttribLocation(shaderProgram, 'aOffset');
    const aScale = gl.getAttribLocation(shaderProgram, 'aScale');
    const aPid = gl.getAttribLocation(shaderProgram, 'aPid');
    const aUtid = gl.getAttribLocation(shaderProgram, 'aUtid');

    const uScreenSpaceTF =
        assertExists(gl.getUniformLocation(shaderProgram, 'uScreenSpaceTF'));
    const uTF = assertExists(gl.getUniformLocation(shaderProgram, 'uTF'));
    const uHoveredPid =
        assertExists(gl.getUniformLocation(shaderProgram, 'uHoveredPid'));
    const uHoveredUtid =
        assertExists(gl.getUniformLocation(shaderProgram, 'uHoveredUtid'));

    // Bind unit square vertices
    gl.bindBuffer(gl.ARRAY_BUFFER, vertexBuffer);
    gl.enableVertexAttribArray(aUnitSqVert);
    gl.vertexAttribPointer(aUnitSqVert, 2, gl.FLOAT, false, 0, 0);

    // Bind colors
    gl.bindBuffer(gl.ARRAY_BUFFER, colorBuffer);
    gl.enableVertexAttribArray(aColor);
    gl.vertexAttribPointer(aColor, 3, gl.UNSIGNED_BYTE, true, 0, 0);
    // this line says this attribute only changes for each 1 instance
    gl.vertexAttribDivisor(aColor, 1);

    // Bind offsets and scales
    gl.bindBuffer(gl.ARRAY_BUFFER, positionBuffer);
    gl.enableVertexAttribArray(aOffset);
    gl.vertexAttribPointer(aOffset, 2, gl.FLOAT, false, 4 * 4, 0);
    gl.vertexAttribDivisor(aOffset, 1);
    gl.enableVertexAttribArray(aScale);
    gl.vertexAttribPointer(aScale, 2, gl.FLOAT, false, 4 * 4, 2 * 4);
    gl.vertexAttribDivisor(aScale, 1);

    gl.bindBuffer(gl.ARRAY_BUFFER, utidsAndPidsBuffer);
    gl.enableVertexAttribArray(aPid);
    gl.vertexAttribIPointer(aPid, 1, gl.SHORT, 2 * 2, 1 * 2);
    gl.vertexAttribDivisor(aPid, 1);
    gl.enableVertexAttribArray(aUtid);
    gl.vertexAttribIPointer(aUtid, 1, gl.SHORT, 2 * 2, 0);
    gl.vertexAttribDivisor(aUtid, 1);

    return {
      vertexBuffer,
      shaderProgram,
      colorBuffer,
      positionBuffer,
      utidsAndPidsBuffer,
      vertexArray,
      uScreenSpaceTF,
      uTF,
      uHoveredPid,
      uHoveredUtid,
    };
  }

  clear(): void {
    throw new Error('Not supported');
  }

  get children(): Object2D[] {
    throw new Error('Not supported');
  }

  addChild(_object: Object2D): void {
    throw new Error('Not supported');
  }

  removeChild(_object: Object2D): void {
    throw new Error('Not supported');
  }

  draw(ctx: RenderContext): void {
    const {gl, offset, scale} = ctx;
    if (!gl) return;

    if (!this.initialized) {
      this.glThings = this.initializeGLStuff(gl);
      this.initialized = true;
    }

    if (!this.glThings) return;

    if (this.dirtyBuffers) {
      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.colorBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, this.colors, gl.DYNAMIC_DRAW);

      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.positionBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, this.positions, gl.DYNAMIC_DRAW);

      gl.bindBuffer(gl.ARRAY_BUFFER, this.glThings.utidsAndPidsBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, this.utidsAndPids, gl.DYNAMIC_DRAW);

      this.dirtyBuffers = false;
    }

    const {
      shaderProgram,
      vertexArray,
      uHoveredPid,
      uScreenSpaceTF,
      uTF,
      uHoveredUtid,
    } = this.glThings;


    gl.useProgram(shaderProgram);
    gl.bindVertexArray(vertexArray);

    gl.uniform1i(uHoveredPid, this.hoveredPid);
    gl.uniform1i(uHoveredUtid, this.hoveredUtid);

    // Create the screen space transform matrix
    const tfSS = makeScreenSpaceTransform(gl);
    gl.uniformMatrix4fv(uScreenSpaceTF, false, tfSS);

    // Create the transform between time, 0 and screen space coords in pixels
    const tf = makeTransform(this, offset, scale);
    gl.uniformMatrix4fv(uTF, false, tf);

    gl.drawArraysInstanced(
        gl.TRIANGLE_STRIP,
        0,                          // offset
        4,                          // num vertices per instance
        this.positions.length / 4,  // num instances
    );
  }
}
