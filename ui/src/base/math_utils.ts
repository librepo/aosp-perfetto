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

// Restrict the value of a number between two values (inclusive)
export function clamp(val: number, lower: number, upper: number): number {
  return Math.max(lower, Math.min(upper, val));
}

export type CardinalDirection = 'North'|'South'|'East'|'West';

// Slow and dumb 2D vector class.
export class Vec2 {
  constructor(readonly x: number, readonly y: number) {
    Object.freeze(this);
  }

  // Create a unit vector pointing in a given direction.
  static unitVector(dir: CardinalDirection) {
    switch (dir) {
      case 'South':
        return new Vec2(0, 1);
      case 'West':
        return new Vec2(-1, 0);
      case 'East':
        return new Vec2(1, 0);
      case 'North':
        return new Vec2(0, -1);
      default:
        const x: never = dir;
        throw new Error(`Cannot handle dir ${x}`);
    }
  }

  // Add two vectors.
  add(other: Vec2) {
    return new Vec2(this.x + other.x, this.y + other.y);
  }

  // Subtract a vector from this one.
  sub(other: Vec2) {
    return new Vec2(this.x - other.x, this.y - other.y);
  }

  // Scale this vector by some scalar
  scale(scalar: number) {
    return new Vec2(this.x * scalar, this.y * scalar);
  }

  // Find the magnitude of this vector.
  mod() {
    return Math.hypot(this.x, this.y);
  }

  // Find the angle of this vector away from East.
  angle() {
    return Math.atan2(this.y, this.x);
  }
}
