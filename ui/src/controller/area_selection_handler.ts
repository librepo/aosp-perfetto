// Copyright (C) 2021 The Android Open Source Project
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

import {Area} from '../common/state';
import {globals as frontendGlobals} from '../frontend/globals';

function isAreaEqual(area: Area, previousArea?: Area) {
  if (previousArea === undefined || area.startSec !== previousArea.startSec ||
      area.endSec !== previousArea.endSec) {
    return false;
  }
  return area.tracks.every((element, i) => element === previousArea.tracks[i]);
}

export class AreaSelectionHandler {
  private previousArea?: Area;

  hasAreaChanged() {
    const selectedArea = this.extractArea();
    if (!selectedArea) {
      return false;
    }
    return !isAreaEqual(selectedArea, this.previousArea);
  }

  updateArea() {
    this.previousArea = this.extractArea();
  }

  extractArea() {
    const selection = frontendGlobals.state.currentSelection;
    if (selection === null || selection.kind !== 'AREA') {
      return undefined;
    }
    return frontendGlobals.state.areas[selection.areaId];
  }
}
