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

export enum SearchTimelineSource {
  SLICE = 0,
  SCHED = 1,
  THREAD_STATE = 2,
  ANDROID_LOGS = 3,
}

// FIXME: add "android_logs".
export type SearchSqlSource =
  | 'slice'
  | 'sched'
  | 'thread_state'
  | 'android_logs'
  | 'process'
  | 'thread';

export interface SearchTimelineResults {
  count: number;

  eventIds: Int32Array;
  tses: BigInt64Array;
  durs: BigInt64Array;
  // Values of sources correspond to `TimelineSearchSource` enum.
  sources: Int8Array;
  // Meaning of the trackIds depends on the source: it's SQL track id for 'slice', cpu for 'sched', utid for 'thread_state' and 0 for 'android_logs'.
  trackIds: Int32Array;
}

// A lightweight description of search results, used to display the high-level stats about a search.
export type SearchResultPreview =
  | {
      kind: 'search_in_progress';
    }
  | {
      kind: 'result_available';
      currentResultIndex?: number;
      searchResultCount: number;
      currentResultTrackUri?: string;
    };

// The detailed result of a search query, needed to navigate the user through the results.
export interface SearchResultData {
  searchQuery: string;

  id: number;
  totalCount: number;

  // Results which can be selected on the timeline.
  timeline: SearchTimelineResults;

  counts: {[key in SearchSqlSource]: number};

  // Tracks are a special case, as they are not coming from SQL.
  tracks: string[];
}
