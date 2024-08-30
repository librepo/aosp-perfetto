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

import {searchSegment} from '../../base/binary_search';
import {TimeSpan} from '../../base/time';
import {raf} from '../../core/raf_scheduler';
import {LegacySelection} from '../../core/selection_manager';
import {asUtid} from '../../trace_processor/sql_utils/core_types';
import {globals} from '../globals';
import {findSchedTrack} from '../widgets/sched';
import {findSliceTrack} from '../widgets/slice';
import {findThreadStateTrack} from '../widgets/thread_state';
import {executeSearchQuery} from './query';
import {SearchResultData, SearchTimelineSource} from './search_result';
import {addSearchResultTab} from './search_result_tab';

export class SearchManager {
  public search(query: string) {
    if (query === '') {
      this.reset();
      return;
    }
    if (this.currentSearch === query) return;

    this.currentSearch = query;
    this.currentResult = undefined;
    this.searchImpl();

    globals.searchResult = {
      kind: 'search_in_progress',
    };
  }

  public currentSearchIndex(): number {
    return this._currentSearchIndex;
  }

  public trackUriForCurrentSearchResult(): string | undefined {
    if (this.searchInProgress) return undefined;
    if (this.currentResult === undefined) return undefined;

    const index = this._currentSearchIndex;
    const id = this.currentResult.timeline.eventIds[index];
    const source = this.currentResult.timeline.sources[index];
    const trackId = this.currentResult.timeline.trackIds[index];
    if (id === undefined) return;

    return getSelectionForTimelineResult(id, source, trackId)?.trackUri;
  }

  public resultCount(): number | undefined {
    return this.currentResult?.timeline.eventIds.length;
  }

  public step(reverse: boolean = false) {
    // If the data is not available, do nothing.
    if (this.currentResult === undefined) return;

    const index = executeSearch(
      reverse,
      this._currentSearchIndex,
      globals.timeline.visibleWindow.toTimeSpan(),
      this.currentResult,
    );
    selectTimelineResult(this.currentResult, index);
    this._currentSearchIndex = index;
    globals.searchResult = {
      kind: 'result_available',
      currentResultIndex: index + 1,
      searchResultCount: this.currentResult.timeline.count,
    };
  }

  public reset() {
    this._currentSearchIndex = -1;
    this.currentSearch = undefined;
    this.currentResult = undefined;
    globals.searchResult = undefined;
  }

  public isSearchInProgress(): boolean {
    return this.searchInProgress;
  }

  public clearSelection() {
    this._currentSearchIndex = -1;
  }

  private async searchImpl() {
    if (this.currentSearch === undefined) return;
    if (this.searchInProgress) return;

    this.searchInProgress = true;
    const id = ++this.lastSearchId;
    executeSearchQuery(this.currentSearch, id).then((result) => {
      this.searchInProgress = false;
      if (this.currentSearch === result.searchQuery) {
        this.currentResult = result;
        addSearchResultTab(result);
        globals.searchResult = {
          kind: 'result_available',
          searchResultCount: result.timeline.count,
        };
        raf.scheduleFullRedraw();
      } else {
        // If the search query has been changed since the query was started,
        // start a new search.
        this.searchImpl();
      }
    });
  }

  private currentSearch?: string;
  private currentResult?: SearchResultData;
  private _currentSearchIndex: number = -1;

  private searchInProgress: boolean = false;
  private lastSearchId = -1;
}

// FIXME(altimin): this should be moved to be created by a plugin-like API, as it's really needed only for command implementation.
export const searchManager = new SearchManager();

function previousResult(result: SearchResultData, current: number): number {
  let index = current - 1;
  if (index < 0) {
    index = result.timeline.count - 1;
  }
  return index;
}

function nextResult(result: SearchResultData, current: number): number {
  return (current + 1) % result.timeline.count;
}

export function executeSearch(
  reverse: boolean,
  index: number,
  vizWindow: TimeSpan,
  result: SearchResultData,
): number {
  const startNs = vizWindow.start;
  const endNs = vizWindow.end;

  const tses = result.timeline.tses;
  const currentTs = tses[index];

  // If the value of |globals.currentSearchResults.totalResults| is 0,
  // it means that the query is in progress or no results are found.
  if (result.timeline.count === 0) {
    return 0;
  }

  // If this is a new search or the currentTs is not in the viewport,
  // select the first/last item in the viewport.
  if (
    index === -1 ||
    (currentTs !== -1n && (currentTs < startNs || currentTs > endNs))
  ) {
    if (reverse) {
      const [smaller] = searchSegment(tses, endNs);
      // If there is no item in the viewport just go to the previous.
      if (smaller === -1) {
        return previousResult(result, index);
      } else {
        return smaller;
      }
    } else {
      const [, larger] = searchSegment(tses, startNs);
      // If there is no item in the viewport just go to the next.
      if (larger === -1) {
        return nextResult(result, index);
      } else {
        return larger;
      }
    }
  } else {
    // If the currentTs is in the viewport, increment the index.
    if (reverse) {
      return previousResult(result, index);
    } else {
      return nextResult(result, index);
    }
  }
}

function getSelectionForTimelineResult(
  id: number,
  source: number,
  trackId: number,
): LegacySelection | undefined {
  switch (source) {
    case SearchTimelineSource.SLICE: {
      const track = findSliceTrack(trackId);
      if (track === undefined) return;
      return {
        id,
        kind: 'SLICE',
        trackUri: track.uri,
        table: 'slice',
      };
    }
    case SearchTimelineSource.SCHED: {
      const track = findSchedTrack(trackId);
      if (track === undefined) return;
      return {
        id,
        kind: 'SCHED_SLICE',
        trackUri: track.uri,
      };
    }
    case SearchTimelineSource.THREAD_STATE: {
      const track = findThreadStateTrack(asUtid(trackId));
      if (track === undefined) return;
      return {
        id,
        kind: 'THREAD_STATE',
        trackUri: track.uri,
      };
    }
    case SearchTimelineSource.ANDROID_LOGS:
      const logTracks = globals.trackManager
        .getAllTracks()
        .filter((td) => td.tags?.kind === 'AndroidLogTrack');
      if (logTracks.length === 0) return;
      return {
        kind: 'LOG',
        id,
        trackUri: logTracks[0].uri,
      };
  }
  return undefined;
}

function selectTimelineResult(
  result: SearchResultData,
  index: number,
): LegacySelection | undefined {
  const id = result.timeline.eventIds[index];
  const source = result.timeline.sources[index];
  const trackId = result.timeline.trackIds[index];

  if (id === undefined) return;

  const selection = getSelectionForTimelineResult(id, source, trackId);
  if (selection === undefined) return undefined;

  globals.setLegacySelection(selection, {
    clearSearch: false,
    pendingScrollId: id,
    switchToCurrentSelectionTab: true,
  });
  return selection;
}
