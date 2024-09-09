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

import {globals, LegacySelectionDetails} from '../frontend/globals';
import {Engine} from '../trace_processor/engine';
import {Controller} from './controller';
import {LegacySelection, SelectionKind} from '../public/selection';
import {getSched, getSchedWakeupInfo} from '../trace_processor/sql_utils/sched';
import {
  asSchedSqlId,
  asSliceSqlId,
} from '../trace_processor/sql_utils/core_types';
import {getThreadState} from '../trace_processor/sql_utils/thread_state';
import {getSlice} from '../trace_processor/sql_utils/slice';
import {publishLegacySelectionDetails} from '../frontend/publish';

export interface SelectionControllerArgs {
  engine: Engine;
}

// This class queries the TP for the details on a specific slice that has
// been clicked.
export class SelectionController extends Controller<'main'> {
  private lastSelectedId?: number | string;
  private lastSelectedKind?: string;
  constructor(private args: SelectionControllerArgs) {
    super('main');
  }

  run() {
    const selection = globals.selectionManager.legacySelection;
    if (!selection) return;

    const selectWithId: SelectionKind[] = [
      'SLICE',
      'SCHED_SLICE',
      'HEAP_PROFILE',
      'THREAD_STATE',
    ];
    if (
      !selectWithId.includes(selection.kind) ||
      (selectWithId.includes(selection.kind) &&
        selection.id === this.lastSelectedId &&
        selection.kind === this.lastSelectedKind)
    ) {
      return;
    }
    const selectedId = selection.id;
    const selectedKind = selection.kind;
    this.lastSelectedId = selectedId;
    this.lastSelectedKind = selectedKind;

    if (selectedId === undefined) return;
    this.getLegacySelectionDetails(selection).then((details) => {
      if (details === undefined) return;
      publishLegacySelectionDetails(details);
    });
  }

  async getLegacySelectionDetails(
    selection: LegacySelection,
  ): Promise<LegacySelectionDetails | undefined> {
    if (selection.kind === 'SCHED_SLICE') {
      const sched = await getSched(
        this.args.engine,
        asSchedSqlId(selection.id),
      );
      if (sched === undefined) {
        return undefined;
      }
      const wakeup = await getSchedWakeupInfo(this.args.engine, sched);
      return {
        id: selection.id,
        ts: sched.ts,
        dur: sched.dur,
        wakeupTs: wakeup?.wakeupTs,
        wakerCpu: wakeup?.wakerCpu,
      };
    } else if (selection.kind === 'THREAD_STATE') {
      const threadState = await getThreadState(this.args.engine, selection.id);
      if (threadState === undefined) {
        return undefined;
      }
      return {
        id: selection.id,
        ts: threadState.ts,
        dur: threadState.dur,
      };
    } else if (selection.kind === 'SLICE') {
      const slice = await getSlice(
        this.args.engine,
        asSliceSqlId(selection.id),
      );
      if (slice === undefined) {
        return undefined;
      }
      return {
        id: selection.id,
        ts: slice.ts,
        dur: slice.dur,
      };
    }
    return undefined;
  }
}
