// Copyright (C) 2024 The Android Open Source Project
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

import {Vector, vectorAdd, vectorScale} from '../geom';
import {assertUnreachable} from '../logging';

const DEFAULT_ARROW_CAP_SIZE = 5;

export enum CardinalDirection {
  North,
  South,
  East,
  West,
}

export interface ArrowCapStyle {
  cap: 'arrow' | 'circle' | 'none';
  size: number;
}

export function drawBezierArrow(
  ctx: CanvasRenderingContext2D,
  start: Vector,
  end: Vector,
  startOrientation: CardinalDirection,
  endOrientation: CardinalDirection,
  bezierOffset: number = 30,
  startStyle: ArrowCapStyle = {cap: 'none', size: DEFAULT_ARROW_CAP_SIZE},
  endStyle: ArrowCapStyle = {cap: 'none', size: DEFAULT_ARROW_CAP_SIZE},
): void {
  const startRetreat = drawArrowEnd(ctx, start, startOrientation, startStyle);
  const endRetreat = drawArrowEnd(ctx, end, endOrientation, endStyle);

  const startRetreatVec = vectorScale(
    orientationToUnitVector(startOrientation),
    startRetreat,
  );
  const endRetreatVec = vectorScale(
    orientationToUnitVector(endOrientation),
    endRetreat,
  );

  start = vectorAdd(start, startRetreatVec);
  end = vectorAdd(end, endRetreatVec);

  const startOffset = vectorScale(
    orientationToUnitVector(startOrientation),
    bezierOffset,
  );
  const endOffset = vectorScale(
    orientationToUnitVector(endOrientation),
    bezierOffset,
  );

  const cp1 = vectorAdd(start, startOffset);
  const cp2 = vectorAdd(end, endOffset);

  ctx.beginPath();
  ctx.moveTo(start.x, start.y);
  ctx.bezierCurveTo(cp1.x, cp1.y, cp2.x, cp2.y, end.x, end.y);
  ctx.stroke();
}

function drawArrowEnd(
  ctx: CanvasRenderingContext2D,
  pos: Vector,
  orientation: CardinalDirection,
  style: ArrowCapStyle,
): number {
  switch (style.cap) {
    case 'arrow':
      drawTriangle(ctx, pos, orientation, style.size);
      return style.size;
    case 'circle':
      drawCircle(ctx, pos, style.size / 2);
      return 0;
    case 'none':
      return 0;
    default:
      assertUnreachable(style.cap);
  }
}

function orientationToAngle(orientation: CardinalDirection): number {
  switch (orientation) {
    case CardinalDirection.North:
      return 0;
    case CardinalDirection.East:
      return Math.PI / 2;
    case CardinalDirection.South:
      return Math.PI;
    case CardinalDirection.West:
      return (3 * Math.PI) / 2;
    default:
      assertUnreachable(orientation);
  }
}

function orientationToUnitVector(orientation: CardinalDirection): Vector {
  switch (orientation) {
    case CardinalDirection.North:
      return {x: 0, y: -1};
    case CardinalDirection.East:
      return {x: 1, y: 0};
    case CardinalDirection.South:
      return {x: 0, y: 1};
    case CardinalDirection.West:
      return {x: -1, y: 0};
    default:
      assertUnreachable(orientation);
  }
}

function drawTriangle(
  ctx: CanvasRenderingContext2D,
  pos: Vector,
  orientation: CardinalDirection,
  size: number,
) {
  ctx.save();
  ctx.translate(pos.x, pos.y);
  ctx.rotate(orientationToAngle(orientation));
  ctx.scale(size, size);

  ctx.beginPath();
  ctx.moveTo(0, 0);
  ctx.lineTo(-1, -1);
  ctx.lineTo(1, -1);
  ctx.closePath();
  ctx.fill();

  ctx.restore();
}

function drawCircle(
  ctx: CanvasRenderingContext2D,
  pos: Vector,
  radius: number,
) {
  ctx.beginPath();
  ctx.arc(pos.x, pos.y, radius, 0, 2 * Math.PI);
  ctx.closePath();
  ctx.fill();
}
