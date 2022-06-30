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
import {TrackData} from '../../common/track_data';

export const PERF_SAMPLES_PROFILE_TRACK_KIND = 'PerfSamplesProfileTrack';

export interface Data extends TrackData {
  tsStartsNs: Float64Array;
}

export interface Upid {
  kind: 'UPID', upid: number,
}

export interface Utid {
  kind: 'UTID', utid: number,
}

export type UpidOrUtid = Upid|Utid;

export function CollectUpidsOrUtids(values: UpidOrUtid[]):
    {upids: number[], utids: number[]} {
  const result: {
    upids: number[],
    utids: number[],
  } = {
    upids: [],
    utids: [],
  };
  for (const value of values) {
    switch (value.kind) {
      case 'UPID':
        result.upids.push(value.upid);
        break;
      case 'UTID':
        result.utids.push(value.utid);
        break;
    }
  }
  return result;
}

export function toUtid(utid: number): Utid {
  return {
    utid,
    kind: 'UTID',
  };
}

export function toUpid(upid: number): Upid {
  return {
    upid,
    kind: 'UPID',
  };
}

export interface Config {
  upid: number,
      // Perf samples track can either correspond to a process or a thread.
      utid?: number,
}
