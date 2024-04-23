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
import {LONG, NUM, STR} from '../trace_processor/query_result';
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
    const searchLiteral = escapeSearchQuery(search);
    const searchNum = parseFloat(searchLiteral);
    let idSearch = '';
    if (!isNaN(searchNum) && isFinite(searchNum)) {
      idSearch = `or slice_id = ${searchNum}`;
    }

    const res = await this.engine.query(`
      select *
      from (
        select
          id as eventId,
          ts,
          'slice' as source,
          track_id as sourceId
        from slice
        where slice.name glob ${searchLiteral} ${idSearch}
        -- Intentional union to remove duplicate slices which have both an arg
        -- and name matching.
        union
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
      )
      union all
      select
        id as eventId,
        ts,
        'android_log' as source,
        null as sourceId
      from android_logs
      where msg glob ${searchLiteral}
      order by ts
      limit ${SEARCH_LIMIT}
    `);

    const searchResults: CurrentSearchResults = {
      eventIds: new Float64Array(0),
      tsStarts: new BigInt64Array(0),
      sources: [],
      trackKeys: [],
      totalResults: 0,
    };

    const lowerSearch = search.toLowerCase();
    for (const track of Object.values(globals.state.tracks)) {
      if (!exists(track?.uri)) {
        continue;
      }
      if (track.name.toLowerCase().indexOf(lowerSearch) === -1) {
        continue;
      }
      searchResults.totalResults++;
      searchResults.sources.push('track');
      searchResults.trackKeys.push(track.key);
    }

    const rows = res.numRows();
    searchResults.eventIds = new Float64Array(
      searchResults.totalResults + rows,
    );
    searchResults.tsStarts = new BigInt64Array(
      searchResults.totalResults + rows,
    );
    for (let i = 0; i < searchResults.totalResults; ++i) {
      searchResults.eventIds[i] = -1;
      searchResults.tsStarts[i] = -1n;
    }

    const it = res.iter({
      eventId: NUM,
      ts: LONG,
      source: STR,
      sourceId: NUM,
    });
    for (; it.valid(); it.next()) {
      let trackId;
      if (it.source === 'slice') {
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
      if (trackId === undefined) {
        continue;
      }

      const i = searchResults.totalResults++;
      searchResults.eventIds[i] = it.eventId;
      searchResults.tsStarts[i] = it.ts;
      searchResults.sources.push(it.source as SearchSource);
      searchResults.trackKeys.push(trackId);
    }
    return searchResults;
  }
}
