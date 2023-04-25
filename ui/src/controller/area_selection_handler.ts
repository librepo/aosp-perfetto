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

import {Area, AreaById} from '../common/state';
import {globals} from '../frontend/globals';

export class AreaSelectionHandler {
  private previousArea?: Area;

  getAreaChange(): [boolean, AreaById|undefined] {
    const currentSelection = globals.state.currentSelection;
    if (currentSelection === null || currentSelection.kind !== 'AREA') {
      return [false, undefined];
    }

    const selectedArea = globals.state.areas[currentSelection.areaId];
    if (this.areaChanged(selectedArea)) {
      this.previousArea = selectedArea;
      return [true, selectedArea];
    } else {
      return [false, selectedArea];
    }
  }

  private areaChanged(selectedArea: AreaById): boolean {
    // Area is considered changed if:
    // 1. The new area is defined and the old area undefined.
    if (this.previousArea === undefined && selectedArea !== undefined) {
      this.previousArea = selectedArea;
      return true;
    }

    // 2. The new area is undefined and the old area defined (viceversa from 1).
    if (this.previousArea !== undefined && selectedArea === undefined) {
      this.previousArea = selectedArea;
      return true;
    }

    if (this.previousArea !== undefined && selectedArea !== undefined) {
      // 3. Both areas are defined but their start or end times differ.
      if (this.previousArea.start !== selectedArea.start ||
          this.previousArea.end !== selectedArea.end) {
        this.previousArea = selectedArea;
        return true;
      }

      // 4. Both areas are defined but their tracks differ.
      for (let i = 0; i < selectedArea.tracks.length; ++i) {
        if (selectedArea.tracks[i] !== this.previousArea.tracks[i]) {
          this.previousArea = selectedArea;
          return true;
        }
      }
    }

    return false;
  }
}
