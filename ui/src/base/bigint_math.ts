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

export class BigintMath {
  static INT64_MAX: bigint = 9223372036854775807n;

  // Return the smallest power of 2 which is not smaller than n
  static bitCeil(n: bigint): bigint {
    let result = 1n;
    while (result < n) {
      result <<= 1n;
    }
    return result;
  };

  // Return the largest power of 2 which is not larger than n
  static bitFloor(n: bigint): bigint {
    let result = 1n;
    while ((result << 1n) <= n) {
      result <<= 1n;
    }
    return result;
  };

  // Return the largest integral multiple of step which is not larger than n
  static quantize(n: bigint, step: bigint): bigint {
    step = BigintMath.max(1n, step);
    return step * (n / step);
  }

  // Return the nearest integral multiple of step
  static quantizeRound(n: bigint, step: bigint): bigint {
    step = BigintMath.max(1n, step);
    const halfStep = BigintMath.max(1n, step / 2n);
    return step * ((n + halfStep) / step);
  }

  // Return the greater of a and b
  static max(a: bigint, b: bigint): bigint {
    return a > b ? a : b;
  }

  // Return the smaller of a and b
  static min(a: bigint, b: bigint): bigint {
    return a < b ? a : b;
  }

  // Returns the number of 1 bits in n
  static popcount(n: bigint): number {
    if (n < 0n) {
      throw Error(`Can\'t get popcount of negative number ${n}`);
    }
    let count = 0;
    while (n) {
      count += Number(n & 1n);
      n >>= 1n;
    }
    return count;
  }
}
