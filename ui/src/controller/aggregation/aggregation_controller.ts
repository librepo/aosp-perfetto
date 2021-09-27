// Copyright (C) 2019 The Android Open Source Project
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

import {Actions} from '../../common/actions';
import {AggregateData} from '../../common/aggregation_data';
import {Engine} from '../../common/engine';
import {
  SLICE_AGGREGATION_PIVOT_TABLE_ID
} from '../../common/pivot_table_common';
import {Area, Sorting} from '../../common/state';
import {publishAggregateData} from '../../frontend/publish';
import {Controller} from '../controller';
import {globals} from '../globals';

export interface AggregationControllerArgs {
  engine: Engine;
  kind: string;
}

function isAreaEqual(area: Area, previousArea?: Area) {
  if (previousArea === undefined || area.startSec !== previousArea.startSec ||
      area.endSec !== previousArea.endSec) {
    return false;
  }
  return area.tracks.every((element, i) => element === previousArea.tracks[i]);
}

export abstract class AggregationController extends Controller<'main'> {
  readonly kind: string;
  protected previousArea?: Area;
  protected previousSorting?: Sorting;
  protected requestingData = false;
  protected queuedRequest = false;

  abstract getAggregateData(area: Area, areaChanged: boolean):
      Promise<AggregateData>;
  abstract getTabName(): string;

  constructor(protected args: AggregationControllerArgs) {
    super('main');
    this.kind = this.args.kind;
  }

  run() {
    const selection = globals.state.currentSelection;
    if (selection === null || selection.kind !== 'AREA') {
      globals.dispatch(Actions.deletePivotTable(
          {pivotTableId: SLICE_AGGREGATION_PIVOT_TABLE_ID}));
      publishAggregateData({
        data: {
          tabName: this.getTabName(),
          columns: [],
          strings: [],
          columnSums: [],
        },
        kind: this.args.kind
      });
      return;
    }
    const selectedArea = globals.state.areas[selection.areaId];
    const aggregatePreferences =
        globals.state.aggregatePreferences[this.args.kind];

    const areaChanged = !isAreaEqual(selectedArea, this.previousArea);
    const sortingChanged = aggregatePreferences &&
        this.previousSorting !== aggregatePreferences.sorting;
    if (!areaChanged && !sortingChanged) return;

    if (this.requestingData) {
      this.queuedRequest = true;
    } else {
      this.requestingData = true;
      if (sortingChanged) this.previousSorting = aggregatePreferences.sorting;
      if (areaChanged) this.previousArea = Object.assign({}, selectedArea);
      this.getAggregateData(selectedArea, areaChanged)
          .then(data => publishAggregateData({data, kind: this.args.kind}))
          .finally(() => {
            this.requestingData = false;
            if (this.queuedRequest) {
              this.queuedRequest = false;
              this.run();
            }
          });
    }
  }
}
