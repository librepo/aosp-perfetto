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

import {THREAD_STATE_TRACK_KIND} from '../tracks/thread_state';
import {exists} from '../base/utils';
import {
  CurrentSearchResults,
  SEARCH_LIMIT,
  SearchSource,
} from '../common/search_data';
import {OmniboxState} from '../common/state';
import {globals} from '../frontend/globals';
import {publishSearchResult} from '../frontend/publish';
import {Engine} from '../trace_processor/engine';
import {LONG_NULL, NUM, NUM_NULL, STR} from '../trace_processor/query_result';
import {escapeSearchQuery} from '../trace_processor/query_utils';
import {Controller} from './controller';

export interface SearchControllerArgs {
  engine: Engine;
}

export class SearchController extends Controller<'main'> {
  private engine: Engine;
  private previousOmniboxState?: OmniboxState;
  private updateInProgress: boolean;

  constructor(args: SearchControllerArgs) {
    super('main');
    this.engine = args.engine;
    this.updateInProgress = false;
  }

  run() {
    if (this.updateInProgress) {
      return;
    }

    const visibleState = globals.state.frontendLocalState.visibleState;
    const omniboxState = globals.state.omniboxState;
    if (
      visibleState === undefined ||
      omniboxState === undefined ||
      omniboxState.mode !== 'SEARCH'
    ) {
      return;
    }

    const newOmniboxState = omniboxState;
    if (this.previousOmniboxState === newOmniboxState) {
      return;
    }

    this.previousOmniboxState = newOmniboxState;
    const search = newOmniboxState.omnibox;
    if (search === '' || !newOmniboxState.execute) {
      publishSearchResult({
        eventIds: new Float64Array(0),
        tsStarts: new BigInt64Array(0),
        trackKeys: [],
        sources: [],
        totalResults: 0,
      });
      return;
    }

    this.updateInProgress = true;
    this.specificSearch(search)
      .then((searchResults) => {
        publishSearchResult(searchResults);
      })
      .finally(() => {
        this.updateInProgress = false;
        this.run();
      });
  }

  onDestroy() {}

  private async specificSearch(search: string) {
    const utidToTrackKey = new Map();
    for (const track of Object.values(globals.state.tracks)) {
      if (!exists(track?.uri)) {
        continue;
      }
      const tInfo = globals.trackManager.resolveTrackInfo(track.uri);
      if (tInfo?.kind === THREAD_STATE_TRACK_KIND && exists(tInfo.utid)) {
        utidToTrackKey.set(tInfo.utid, track.key);
      }
    }

    const searchLiteral = escapeSearchQuery(search);
    const searchNum = parseFloat(searchLiteral);
    let idSearch = '';
    if (!isNaN(searchNum) && isFinite(searchNum)) {
      idSearch = `or slice_id = ${searchNum}`;
    }

    const res = await this.engine.query(`
      with searched_threads as (
        select utid
        from thread
        where name glob ${searchLiteral}
        -- Intentional union to remove duplicates of threads + processes which
        -- have the same name.
        union
        select utid
        from process
        cross join thread on thread.upid = process.upid and thread.is_main_thread
        where process.name glob ${searchLiteral}
      )
      select
        id as eventId,
        ts,
        'slice' as source,
        track_id as sourceId
      from slice
      where slice.name glob ${searchLiteral} ${idSearch}
      select
        slice.id as eventId,
        slice.ts,
        'slice' as source,
        slice.track_id as sourceId
      from args
      join slice using (arg_set_id)
      where
        args.string_value glob ${searchLiteral}
        or args.key glob ${searchLiteral}
      union all
      select
        id as eventId,
        ts,
        'android_log' as source,
        null as sourceId
      from android_logs
      where msg glob ${searchLiteral}
      union all
      select
        null as eventId,
        null as ts,
        'thread_state' as source,
        utid as sourceId
      from searched_threads
      join _sched_summary using (utid)
      union all
      select
        null as eventId,
        null as ts,
        'track' as source,
        thread_track.id as sourceId
      from searched_threads
      join thread_track using (utid)
      union all
      select
        null as eventId,
        null as ts,
        'track' as source,
        track.id as sourceId
      from track
      where name glob ${searchLiteral}
      order by ts
      limit ${SEARCH_LIMIT}
    `);

    const rows = res.numRows();
    const searchResults: CurrentSearchResults = {
      eventIds: new Float64Array(rows),
      tsStarts: new BigInt64Array(rows),
      sources: [],
      trackKeys: [],
      totalResults: 0,
    };

    const it = res.iter({
      eventId: NUM_NULL,
      ts: LONG_NULL,
      source: STR,
      sourceId: NUM,
    });
    for (; it.valid(); it.next()) {
      let trackId = undefined;
      if (it.source === 'thread_state') {
        trackId = utidToTrackKey.get(it.sourceId);
        it.source = 'track';
      } else if (it.source === 'slice' || it.source === 'track') {
        trackId = globals.trackManager.trackKeyByTrackId.get(it.sourceId);
      } else if (it.source === 'log') {
        const logTracks = Object.values(globals.state.tracks).filter(
          (track) => {
            const trackDesc = globals.trackManager.resolveTrackInfo(track.uri);
            return trackDesc && trackDesc.kind === 'AndroidLogTrack';
          },
        );
        if (logTracks.length > 0) {
          trackId = logTracks[0].key;
        }
      } else {
        throw new Error('Unknown source type');
      }

      const i = searchResults.totalResults++;
      searchResults.eventIds[i] = it.eventId ?? -1;
      searchResults.tsStarts[i] = it.ts ?? -1n;
      searchResults.sources.push(it.source as SearchSource);
      searchResults.trackKeys.push(trackId);
    }
    return searchResults;
  }
}
