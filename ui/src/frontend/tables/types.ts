// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import * as m from 'mithril';

import {range} from '../../base/array_utils';
import {SortDirection} from '../../base/comparison_utils';
import {PopupMenuButtonAttrs} from '../popup_menu';

export interface ColumnDescriptor<T> {
  name: string;
  render: (row: T) => m.Child;
  contextMenu?: PopupMenuButtonAttrs;
}

export class TableState<T> {
  descriptors: ColumnDescriptor<T>[];
  visibleIndices: number[];

  constructor(descriptors: ColumnDescriptor<T>[]) {
    this.descriptors = descriptors;
    this.visibleIndices = range(descriptors.length);
  }
}

export function arrayElement<T extends string|number>(
    name: string, index: number): ColumnDescriptor<T[]> {
  return {
    name,
    render: (row) => row[index],
  };
}

export interface SortingInfo {
  index: number;
  direction: SortDirection;
}

export class TableData<T> {
  data: T[];
  sortingInfo?: SortingInfo;

  constructor(data: T[]) {
    this.data = data;
  }

  reorder(compareFn: (a: T, b: T) => number) {
    this.data.sort(compareFn);
  }
}
