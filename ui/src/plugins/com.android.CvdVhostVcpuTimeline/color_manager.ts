// Copyright (C) 2025 The Android Open Source Project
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

import {UNEXPECTED_PINK} from '../../components/colorizer';

const DEFAULT_SLICE_COLOR = UNEXPECTED_PINK;

const colorPalette = [
  'hsl(0, 70%, 50%)', // Red
  'hsl(120, 70%, 30%)', // Green
  'hsl(240, 70%, 50%)', // Blue
  'hsl(60, 70%, 30%)', // Yellow
  'hsl(300, 70%, 40%)', // Purple
  'hsl(180, 70%, 30%)', // Cyan
  'hsl(45, 70%, 30%)', // Orange
  'hsl(90, 70%, 40%)', // Light Green
];

export class ColorManager {
  private titleToIndexMap: Map<string, number>;
  private usedIndices: Set<number>;

  constructor() {
    this.titleToIndexMap = new Map<string, number>();
    this.usedIndices = new Set<number>();
  }

  getDefaultColorScheme() {
    return DEFAULT_SLICE_COLOR;
  }

  // Function to find the next available index
  getNextAvailableIndex(preferredIndex: number): number {
    let index = preferredIndex;
    for (let i = 0; i < colorPalette.length; i++) {
      index = (preferredIndex + i) % colorPalette.length;
      if (!this.usedIndices.has(index)) {
        this.usedIndices.add(index);
        return index;
      }
    }
    return Math.random() % colorPalette.length;
  }

  // Function to convert a string to a normalized integer index
  hashStringToIndex(str: string): number {
    let hash = 0;
    for (let i = 0; i < str.length; i++) {
      const char = str.charCodeAt(i);
      hash = (hash << 5) - hash + char; // Hashing algorithm
    }
    return Math.abs(hash); // Ensure the index is non-negative
  }

  // Function to get or assign an index for the title
  getIndexForTitle(title: string): number {
    if (this.titleToIndexMap.has(title)) {
      return this.titleToIndexMap.get(title)!;
    }
    // Assign a new index and store it
    const hashIndex = this.hashStringToIndex(title) % colorPalette.length;
    const assignedIndex = this.getNextAvailableIndex(hashIndex);
    this.titleToIndexMap.set(title, assignedIndex);
    return assignedIndex;
  }

  // Function to get color for a title
  getColorForTitle(title: string): string {
    const index = this.getIndexForTitle(title);
    //    console.log("title:", title);
    //    console.log("index:", index);
    //    console.log("color:", colorPalette[index]);
    return colorPalette[index];
  }
}
