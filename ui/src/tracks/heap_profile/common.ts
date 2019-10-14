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
import {TrackData} from '../../common/track_data';

export const HEAP_PROFILE_TRACK_KIND = 'HeapProfileTrack';

export interface Data extends TrackData {
  tsStarts: Float64Array;
}

export interface Config {
  upid: number;
}

const hue = 224;
const saturnation = 45;
const lightness = 70;
const lightnessDarker = 55;

export const HEAP_PROFILE_COLOR = `hsl(${hue}, ${saturnation}%, ${lightness}%)`;
export const HEAP_PROFILE_COLOR_DARKER =
    `hsl(${hue}, ${saturnation}%, ${lightnessDarker}%)`;