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

import {assertExists} from '../base/logging';
import {Area, AreaById} from '../common/state';
import {globals as frontendGlobals} from '../frontend/globals';

export class AreaSelectionHandler {
  private previousArea?: Area;

  getAreaChange(): [boolean, AreaById|undefined] {
    const currentSelection = frontendGlobals.state.currentSelection;
    let selectedArea: AreaById|undefined = undefined;
    if (currentSelection !== null && currentSelection.kind === 'AREA') {
      selectedArea = frontendGlobals.state.areas[currentSelection.areaId];
    }

    /*
     * Area is considered changed if:
     * 1.The new area is defined and the old area undefined.
     * 2.Both areas are defined but their start or end times differ.
     * 3.Both areas are defined but their tracks differ.
     */
    let hasAreaChanged = !!selectedArea && !this.previousArea;
    if (selectedArea && this.previousArea) {
      if (selectedArea.startSec !== this.previousArea.startSec ||
          selectedArea.endSec !== this.previousArea.endSec) {
        hasAreaChanged = true;
      } else {
        hasAreaChanged =
            !(selectedArea.tracks.length === this.previousArea.tracks.length &&
              selectedArea.tracks.every(
                  (element, i) =>
                      element === assertExists(this.previousArea).tracks[i]));
      }
    }

    if (hasAreaChanged) {
      this.previousArea = selectedArea;
    }

    return [hasAreaChanged, selectedArea];
  }
}
