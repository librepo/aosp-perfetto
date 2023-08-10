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

import {EngineProxy} from '../../common/engine';
import {LONG, NUM, STR} from '../../common/query_result';
import {duration, Time, time} from '../../common/time';
import {VegaView} from '../../frontend/widgets/vega_view';

const USER_CATEGORY = 'User';
const APPLIED_CATEGORY = 'Applied';

interface ScrollDeltaPlotDatum {
  // What type of data this is - user scroll or applied scroll. This is used
  // to denote the color of the data point.
  category: string;
  offset: number;
  traceIds: string;
  ts: number;
  delta: number;
}

// JSON spec for a scatter plot; data should take the form of an array of
// ScrollDeltaPlotDatum points.
const SPEC_DELTA_PLOT = `
{
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "description": "Scatter plot showcasing the pixel offset deltas between user scrolling and applied scrolling.",
  "width": "container",
  "height": 200,
  "padding": 5,

  "data": {
    "name": "table"
  },

  "mark": {
    "type": "point", 
    "filled": true
  },
  
  "encoding": {
    "x": {
      "field": "ts", 
      "type": "temporal",
      "title": "Time",
      "axis" : {
        "labels": false
      }
    },
    "y": {
      "field": "offset", 
      "type": "quantitative", 
      "title": "Offset (pixels)"
    },
    "color": {
      "field": "category", 
      "type": "nominal",
      "scale": {
        "domain": ["${USER_CATEGORY}", "${APPLIED_CATEGORY}"], 
        "range": ["blue", "red"]
      },
      "legend": {
        "title":null
      }
    },
    "tooltip": [
      {"field": "delta", "type": "quantitative", "title": "Delta"},
      {"field": "traceIds", "type": "nominal", "title": "Trace Ids"}
    ]
  }
}
`;

export interface ScrollDeltaDetails {
  ts: time;
  traceIds: string;
  scrollDelta: number;
  scrollOffset: number;
}

export async function getUserScrollDeltas(
    engine: EngineProxy, startTs: time, dur: duration):
    Promise<ScrollDeltaDetails[]> {
  // Assumes we have run SELECT IMPORT('chrome.chrome_scrolls');
  const queryResult = await engine.query(`
    SELECT
      ts,
      IFNULL(trace_id, "") AS traceId,
      scaled_original_delta_y AS originalDeltaY
    FROM chrome_user_scroll_deltas
    WHERE ts >= ${startTs} AND ts <= ${startTs + dur};
  `);

  const it = queryResult.iter({
    ts: LONG,
    traceId: NUM,
    originalDeltaY: NUM,
  });
  const deltas: ScrollDeltaDetails[] = [];
  let offset = 0;

  for (; it.valid(); it.next()) {
    offset += it.originalDeltaY;
    deltas.push({
      ts: Time.fromRaw(it.ts),
      traceIds: it.traceId.toString(),
      scrollOffset: offset,
      scrollDelta: it.originalDeltaY,
    });
  }

  return deltas;
}

export async function getAppliedScrollDeltas(
    engine: EngineProxy, startTs: time, dur: duration):
    Promise<ScrollDeltaDetails[]> {
  // Assumes we have run SELECT IMPORT('chrome.chrome_scrolls');
  const queryResult = await engine.query(`
    SELECT
      ts,
      IFNULL(trace_ids, "") AS traceIds,
      applied_delta_y * -1 AS appliedDeltaY
    FROM chrome_applied_scroll_deltas
    WHERE ts >= ${startTs} AND ts <= ${startTs + dur}
      AND applied_delta_y IS NOT NULL;
  `);

  const it = queryResult.iter({
    ts: LONG,
    traceIds: STR,
    appliedDeltaY: NUM,
  });
  const deltas: ScrollDeltaDetails[] = [];
  let offset = 0;

  for (; it.valid(); it.next()) {
    offset += it.appliedDeltaY;

    deltas.push({
      ts: Time.fromRaw(it.ts),
      traceIds: it.traceIds,
      scrollOffset: offset,
      scrollDelta: it.appliedDeltaY,
    });
  }

  return deltas;
}

export function buildScrollOffsetsGraph(
    userDeltas: ScrollDeltaDetails[],
    appliedDeltas: ScrollDeltaDetails[]): m.Child {
  const userData = buildOffsetData(userDeltas, USER_CATEGORY);
  const appliedData = buildOffsetData(appliedDeltas, APPLIED_CATEGORY);

  return m(VegaView, {
    spec: SPEC_DELTA_PLOT,
    data: {table: userData.concat(appliedData)},
  });
}

function buildOffsetData(
    deltas: ScrollDeltaDetails[], category: string): ScrollDeltaPlotDatum[] {
  const plotData: ScrollDeltaPlotDatum[] = [];
  for (const delta of deltas) {
    plotData.push({
      category: category,
      ts: Number(delta.ts as BigInt),
      traceIds: delta.traceIds,
      offset: delta.scrollOffset,
      delta: delta.scrollDelta,
    });
  }

  return plotData;
}
