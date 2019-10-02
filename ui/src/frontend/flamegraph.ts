// Copyright (C) 2018 The Android Open Source Project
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

import {CallsiteInfo} from './globals';
import {PanelSize} from './panel';

const FIXED_HEIGHT = 10;
const CANVAS_PERCENTAGE = 0.5;

export class Flamegraph {
  private height = FIXED_HEIGHT;
  private canvasPercentage = CANVAS_PERCENTAGE;

  constructor(height?: number, canvasPercentage?: number) {
    if (height) {
      this.height = height;
    }
    if (canvasPercentage) {
      this.canvasPercentage = canvasPercentage;
    }
  }

  hash(s: string): number {
    let hash = 0x811c9dc5 & 0xfffffff;
    for (let i = 0; i < s.length; i++) {
      hash ^= s.charCodeAt(i);
      hash = (hash * 16777619) & 0xffffffff;
    }
    return hash & 0xff;
  }

  generateColor(name: string|undefined): string {
    if (name === undefined) {
      return 'grey';
    }
    const hue = this.hash(name);
    const saturation = 50;
    return `hsl(${hue}, ${saturation}%, 65%)`;
  }

  draw(
      ctx: CanvasRenderingContext2D, size: PanelSize,
      flamegraphData: Map<number, CallsiteInfo>) {
    if (flamegraphData !== undefined) {
      // Finding total sizeof roots.
      let totalSize = 0;
      flamegraphData.forEach((value: CallsiteInfo) => {
        if (value.parentHash === -1) {
          totalSize += value.totalSize;
        }
      });

      const fixedWidth = size.width * this.canvasPercentage;
      const nodesWidth = new Map<number, number>();
      const nodesStartX = new Map<number, number>();
      const nodesSize = new Map<number, number>();
      const zeroPosition = size.width / 2 + 2;
      let x = zeroPosition;
      let y = 0;
      nodesWidth.set(-1, fixedWidth);
      nodesStartX.set(-1, zeroPosition);
      nodesSize.set(-1, totalSize);

      ctx.fillStyle = 'grey';
      ctx.fillRect(zeroPosition, y, fixedWidth, this.height);
      y += this.height;

      flamegraphData.forEach((value: CallsiteInfo) => {
        x = nodesStartX.get(value.parentHash)!;
        ctx.fillStyle = this.generateColor(value.name);
        const parent = value.parentHash;
        const parentSize = parent === -1 ? totalSize : (nodesSize.get(parent)!);
        const width = value.totalSize / parentSize * nodesWidth.get(parent)!;
        nodesWidth.set(value.hash, width);
        y = this.height * (value.depth + 1);
        ctx.fillRect(x, y, width, this.height);
        ctx.strokeStyle = 'white';
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x, y + this.height);
        ctx.lineTo(x + width, y + this.height);
        ctx.lineTo(x + width, y);
        ctx.moveTo(x, y);
        ctx.lineWidth = 1;
        ctx.closePath();
        ctx.stroke();

        nodesStartX.set(value.hash, x);
        x += width;
        nodesStartX.set(value.parentHash, x);
        nodesSize.set(value.hash, value.totalSize);
      });
    }
  }
}
