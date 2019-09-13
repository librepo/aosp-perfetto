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

export class DiamondMarker {
  private pointX = 0;
  private pointY = 0;
  private width = 0;
  private marginHeight = 0;

  constructor(
      pointX: number, pointY: number, width: number, marginHeight: number) {
    this.pointX = pointX;
    this.pointY = pointY;
    this.width = width;
    this.marginHeight = marginHeight;
  }

  isInMarker(x: number, y: number) {
    // Checking if click is inside marker.
    // (0, 0) x->
    // |            A
    // \/        B / \ D
    // y           \ /
    //              C
    return this.AB(x) <= y /* should be above AB*/ &&
        this.BC(x) >= y /* should be below BC */ &&
        this.CD(x) >= y /* should be below CD*/ &&
        this.DA(x) <= y /* should be above DA */;
  }

  // Given two points, find line that connects them.
  private getLineParams(
      {x1, y1}: {x1: number, y1: number}, {x2, y2}: {x2: number, y2: number}) {
    const k = (y1 - y2) / (x1 - x2);
    const n = (x1 * y2 - x2 * y1) / (x1 - x2);
    return {k, n};
  }

  private AB(x: number) {
    const x1 = this.pointX;
    const y1 = this.marginHeight / 2;
    const x2 = this.pointX - this.width;
    const y2 = this.pointY / 2;
    const {k, n} = this.getLineParams({x1, y1}, {x2, y2});
    return k * x + n;
  }

  private BC(x: number) {
    const x1 = this.pointX - this.width;
    const y1 = this.pointY / 2;
    const x2 = this.pointX;
    const y2 = this.pointY - this.marginHeight / 2;
    const {k, n} = this.getLineParams({x1, y1}, {x2, y2});
    return k * x + n;
  }

  private CD(x: number) {
    const x1 = this.pointX;
    const y1 = this.pointY - this.marginHeight / 2;
    const x2 = this.pointX + this.width;
    const y2 = this.pointY / 2;
    const {k, n} = this.getLineParams({x1, y1}, {x2, y2});
    return k * x + n;
  }

  private DA(x: number) {
    const x1 = this.pointX + this.width;
    const y1 = this.pointY / 2;
    const x2 = this.pointX;
    const y2 = this.marginHeight / 2;
    const {k, n} = this.getLineParams({x1, y1}, {x2, y2});
    return k * x + n;
  }
}
