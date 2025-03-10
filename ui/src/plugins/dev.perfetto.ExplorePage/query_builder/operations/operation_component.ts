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

import m from 'mithril';
import {FilterAttrs, FilterOperation} from './filter';
import {GroupByAttrs, GroupByOperation} from './groupy_by';

export interface OperatorAttrs {
  filter: FilterAttrs;
  groupby: GroupByAttrs;
}

export class Operator implements m.ClassComponent<OperatorAttrs> {
  view({attrs}: m.CVnode<OperatorAttrs>): m.Children {
    return m(
      '',
      m(FilterOperation, attrs.filter),
      m(GroupByOperation, attrs.groupby),
    );
  }
}
