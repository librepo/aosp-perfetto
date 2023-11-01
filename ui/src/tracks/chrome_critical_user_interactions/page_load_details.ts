// Copyright (C) 2023 The Android Open Source Project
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

import m from 'mithril';

import {Time} from '../../base/time';
import {exists} from '../../base/utils';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {Anchor} from '../../widgets/anchor';
import {DetailsShell} from '../../widgets/details_shell';
import {DurationWidget} from '../../widgets/duration';
import {GridLayout, GridLayoutColumn} from '../../widgets/grid_layout';
import {Section} from '../../widgets/section';
import {SqlRef} from '../../widgets/sql_ref';
import {dictToTreeNodes, Tree} from '../../widgets/tree';
import {InteractionDetails} from './interaction_details';
import {LONG, LONG_NULL, NUM, STR} from '../../trace_processor/query_result';

export class PageLoadDetails extends InteractionDetails {
  async loadDetails(): Promise<m.Child> {
    const queryResult = await this.engine.query(`
      SELECT
        navigation_id AS navigationId,
        navigation_start_ts AS ts,
        url,
        fcp AS fcpDuration,
        lcp AS lcpDuration,
        fcp_ts AS fcpTs,
        lcp_ts AS lcpTs,
        dom_content_loaded_event_ts AS domContentLoadedTs,
        load_event_ts AS loadTs,
        mark_fully_loaded_ts AS markFullyLoadedTs,
        mark_fully_visible_ts AS markFullyVisibleTs,
        mark_interactive_ts AS markInteractiveTs
      FROM chrome_page_loads
      WHERE navigation_id = ${this.id}`);

    const iter = queryResult.firstRow({
      navigationId: NUM,
      ts: LONG,
      url: STR,
      fcpDuration: LONG,
      lcpDuration: LONG_NULL,
      fcpTs: LONG,
      lcpTs: LONG,
      domContentLoadedTs: LONG_NULL,
      loadTs: LONG_NULL,
      markFullyLoadedTs: LONG_NULL,
      markFullyVisibleTs: LONG_NULL,
      markInteractiveTs: LONG_NULL,
    });

    const details: {[key: string]: m.Child} = {};
    details['Timestamp'] = m(Timestamp, {ts: Time.fromRaw(iter.ts)});
    details['FCP Timestamp'] = m(Timestamp, {ts: Time.fromRaw(iter.fcpTs)});
    details['FCP Duration'] = m(DurationWidget, {dur: iter.fcpDuration});

    if (Number(iter.lcpTs) != 0) {
      details['LCP Timestamp'] = m(Timestamp, {ts: Time.fromRaw(iter.lcpTs)});
    }
    if (exists(iter.lcpDuration)) {
      details['LCP Duration'] = m(DurationWidget, {dur: iter.lcpDuration});
    }

    if (exists(iter.domContentLoadedTs)) {
      details['DOM Content Loaded Event Timestamp'] =
          m(Timestamp, {ts: Time.fromRaw(iter.domContentLoadedTs)});
    }

    if (exists(iter.loadTs)) {
      details['Load Timestamp'] = m(Timestamp, {ts: Time.fromRaw(iter.loadTs)});
    }

    if (exists(iter.markFullyLoadedTs)) {
      details['Page Timing Mark Fully Loaded Timestamp'] =
          m(Timestamp, {ts: Time.fromRaw(iter.markFullyLoadedTs)});
    }

    if (exists(iter.markFullyVisibleTs)) {
      details['Page Timing Mark Fully Visible Timestamp'] =
          m(Timestamp, {ts: Time.fromRaw(iter.markFullyVisibleTs)});
    }

    if (exists(iter.markInteractiveTs)) {
      details['Page Timing Mark Interactive Timestamp'] =
          m(Timestamp, {ts: Time.fromRaw(iter.markInteractiveTs)});
    }

    details['Navigation ID'] = iter.navigationId;
    details['URL'] =
        m(Anchor,
          {href: iter.url, target: '_blank', icon: 'open_in_new'},
          iter.url);
    details['SQL ID'] = m(SqlRef, {table: 'chrome_page_loads', id: this.id});

    return m(
        DetailsShell,
        {
          title: 'Page Load',
        },
        m(GridLayout,
          m(
              GridLayoutColumn,
              m(
                  Section,
                  {title: 'Details'},
                  m(Tree, dictToTreeNodes(details)),
                  ),
              )));
  }
}
