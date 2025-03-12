// Copyright (C) 2025 The Android Open Source Project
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

import {
  metricsFromTableOrSubquery,
  QueryFlamegraph,
} from '../../components/query_flamegraph';
import {PerfettoPlugin} from '../../public/plugin';
import {AreaSelection, areaSelectionsEqual} from '../../public/selection';
import {Trace} from '../../public/trace';
import {SLICE_TRACK_KIND} from '../../public/track_kinds';
import {Flamegraph} from '../../widgets/flamegraph';

/**
 * This plugin adds the generic aggregations for slice tracks and counter
 * tracks.
 */
export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.MessageQueue';

  async onTraceLoad(ctx: Trace): Promise<void> {
    //ctx.selection.registerAreaSelectionTab(createMqFlameGraphPanel(ctx, true));
    ctx.selection.registerAreaSelectionTab(createMqFlameGraphPanel(ctx, false));
  }
}

function createMqFlameGraphPanel(trace: Trace, isForward: boolean) {
  let previousSelection: AreaSelection | undefined;
  let sliceFlamegraph: QueryFlamegraph | undefined;
  return {
    id: 'mq_flamegraph_selection',
    name: isForward
      ? 'MessageQueue Sending Flamegraph'
      : 'MessageQueue Receiving Flamegraph',
    render(selection: AreaSelection) {
      const selectionChanged =
        previousSelection === undefined ||
        !areaSelectionsEqual(previousSelection, selection);
      previousSelection = selection;
      if (selectionChanged) {
        sliceFlamegraph = computeMqFlamegraph(trace, selection, isForward);
      }

      if (sliceFlamegraph === undefined) {
        return undefined;
      }

      return {isLoading: false, content: sliceFlamegraph.render()};
    },
  };
}

function computeMqFlamegraph(
  trace: Trace,
  currentSelection: AreaSelection,
  isForward: boolean,
) {
  const trackIds = [];
  for (const trackInfo of currentSelection.tracks) {
    if (trackInfo?.tags?.kind !== SLICE_TRACK_KIND) {
      continue;
    }
    if (trackInfo.tags?.trackIds === undefined) {
      continue;
    }
    trackIds.push(...trackInfo.tags.trackIds);
  }
  if (trackIds.length === 0) {
    return undefined;
  }

  const forwardQuery = `
      (
        select *
          from _viz_mq_ancestor_agg!(_mq, _mq_with_names, (
          select s.id, s.name
          from _mq_with_names s
          JOIN slice USING(id)
          WHERE s.ts >= ${currentSelection.start}
            and s.ts <= ${currentSelection.end}
            and s.track_id in (${trackIds.join(',')})
            and slice.name = 'message_queue_send'
          ), parent_id, id)
      )
  `;

  const backwardQuery = `
      (
        select *
          from _viz_mq_ancestor_agg!(_mq_reverse, _mq_with_names_reverse, (
          select s.id, s.name
          from _mq_with_names s
          JOIN slice USING(id)
          JOIN flow ON slice_in = slice.id
          WHERE s.ts >= ${currentSelection.start}
            and s.ts <= ${currentSelection.end}
            and s.track_id in (${trackIds.join(',')})
            and slice.name = 'message_queue_receive'
        ), parent_id, id)
      )
  `;
  const metrics = metricsFromTableOrSubquery(
    isForward ? forwardQuery : backwardQuery,
    [
      {
        name: 'Samples',
        unit: '',
        columnName: 'self_count',
      },
    ],
    'include perfetto module viz.mq;',
  );
  return new QueryFlamegraph(trace, metrics, {
    state: Flamegraph.createDefaultState(metrics),
  });
}
