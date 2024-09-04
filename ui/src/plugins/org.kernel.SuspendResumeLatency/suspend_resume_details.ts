// Copyright (C) 2024 The Android Open Source Project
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

import {AsyncLimiter} from '../../base/async_limiter';
import {Duration, duration, Time, time} from '../../base/time';
import {raf} from '../../core/raf_scheduler';
import {
  Engine,
  LONG,
  NUM,
  STR_NULL,
  THREAD_STATE_TRACK_KIND,
  TrackSelectionDetailsPanel,
} from '../../public';
import m from 'mithril';
import {DetailsShell} from '../../widgets/details_shell';
import {GridLayout} from '../../widgets/grid_layout';
import {Section} from '../../widgets/section';
import {Tree, TreeNode} from '../../widgets/tree';
import {Timestamp} from '../../frontend/widgets/timestamp';
import {DurationWidget} from '../../frontend/widgets/duration';
import {Anchor} from '../../widgets/anchor';
import {scrollToTrackAndTs} from '../../frontend/scroll_helper';
import {globals} from '../../frontend/globals';
import {Actions} from '../../common/actions';

interface SuspendResumeEventDetails {
  ts: time;

  dur: duration;

  utid: number;

  event_type: string;

  device_name: string;

  driver_name: string;

  callback_phase: string;

  thread_state_id: number;
}

export class SuspendResumeDetailsPanel implements TrackSelectionDetailsPanel {
  private readonly queryLimiter = new AsyncLimiter();
  private readonly engine: Engine;
  private id?: number;
  private suspendResumeEventDetails?: SuspendResumeEventDetails;

  constructor(
    engine: Engine,
  ) {
    this.engine = engine;
  }

  render(id: number): m.Children {
    if (id !== this.id) {
      this.id = id;
      this.queryLimiter.schedule(async () => {
        this.suspendResumeEventDetails = await loadSuspendResumeEventDetails(
          this.engine,
          id,
        );
        raf.scheduleFullRedraw();
      });
    }

    return this.renderView();
  }

  private renderView() {
    const eventDetails = this.suspendResumeEventDetails;
    if (eventDetails) {
      const threadInfo = globals.threads.get(eventDetails.utid);
      if (!threadInfo) {
        return null;
      }
      return m(
        DetailsShell,
        {title: 'Suspend / Resume Event', description: `PAKALU PAPITO`},
        m(
          GridLayout,
          m(
            Section,
            {title: 'Properties'},
            m(
              Tree,
              m(TreeNode, {left: 'Device Name', right: eventDetails.device_name}),
              m(TreeNode, {
                left: 'Start time',
                right: m(Timestamp, {ts: eventDetails.ts}),
              }),
              m(TreeNode, {
                left: 'Duration',
                right: m(DurationWidget, {dur: eventDetails.dur}),
              }),
              m(TreeNode, {left: 'Driver Name', right: eventDetails.driver_name}),
              m(TreeNode, {left: 'Callback Phase', right: eventDetails.driver_name}),
              m(TreeNode, {
                left: 'Thread',
                right: m(
                  Anchor,
                  {
                    icon: 'call_made',
                    onclick: () => {
                      this.goToThread(eventDetails.utid, eventDetails.ts, eventDetails.thread_state_id);
                    },
                  },
                  `${threadInfo.threadName} [${threadInfo.tid}]`,
                ),
              }),
              m(TreeNode, {left: 'Event Type', right: eventDetails.event_type}),
            ),
          ),
        ),
      );
    } else {
      return m(DetailsShell, {title: 'Suspend / Resume Event', description: 'Loading...'});
    }
  }

  isLoading(): boolean {
    return this.suspendResumeEventDetails === undefined;
  }

  goToThread(utid: number, ts: time, thread_state_id: number) {
    const threadInfo = globals.threads.get(utid);

    if (
      threadInfo === undefined
    ) {
      return;
    }

    const trackDescriptor = globals.trackManager.findTrack(
      (td) =>
        td.tags?.kind === THREAD_STATE_TRACK_KIND &&
        td.tags?.utid === threadInfo.utid,
    );

    // eslint-disable-next-line @typescript-eslint/strict-boolean-expressions
    if (trackDescriptor) {
      globals.makeSelection(
        Actions.selectThreadState({
          id: thread_state_id,
          trackUri: trackDescriptor.uri,
        }),
      );

      scrollToTrackAndTs(trackDescriptor.uri, ts, true);
    }
  }
}

async function loadSuspendResumeEventDetails(
    engine: Engine,
    id: number,
  ): Promise<SuspendResumeEventDetails> {
    const query = `
        SELECT ts,
               dur,
               utid,
               event_type,
               device_name,
               driver_name,
               callback_phase
        FROM __intrinsic_suspend_resume_slice s
        WHERE s.slice_display_name = (
            SELECT name
            FROM __intrinsic_slice 
            WHERE id = ${id}
        );
    `;

    const slice = await engine.query(query);
    const row = slice.iter({
      ts: LONG,
      dur: LONG,
      utid: NUM,
      event_type: STR_NULL,
      device_name: STR_NULL,
      driver_name: STR_NULL,
      callback_phase: STR_NULL,
    });

    const sqlQuery = `
    SELECT t.id as threadStateId
    FROM thread_state t
    WHERE t.utid = ${row.utid} AND t.ts <= ${row.ts} AND t.ts + t.dur > ${row.ts};
  `;
    const threadStateResult = await engine.query(sqlQuery);
    const row2 = threadStateResult.firstRow({
      threadStateId: NUM,
    });

    return {ts: Time.fromRaw(row.ts),
        dur: Duration.fromRaw(row.dur),
        utid: row.utid,
        event_type: row.event_type !== null ? row.event_type : "N/A",
        device_name: row.device_name !== null ? row.device_name : "N/A",
        driver_name: row.driver_name !== null ? row.driver_name : "N/A",
        callback_phase: row.callback_phase !== null ? row.callback_phase : "N/A",
        thread_state_id: row2.threadStateId,
    };
  }