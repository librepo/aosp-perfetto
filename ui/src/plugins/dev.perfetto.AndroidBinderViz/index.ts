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

import {STR} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {Trace} from '../../public/trace';
import {MetricVisualisation} from '../../public/plugin';
import {PerfettoPlugin} from '../../public/plugin';
import {TrackNode} from '../../public/workspace';

const SPEC = `
{
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "width": "container",
  "height": 300,
  "description": ".",
  "data": {
    "name": "metric"
  },
  "mark": "bar",
  "encoding": {
    "x": {"field": "client_process", "type": "nominal"},
    "y": {"field": "client_dur", "aggregate": "max"}
  }
}
`;

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.AndroidBinderVizPlugin';

  static metricVisualisations(): MetricVisualisation[] {
    return [
      {
        metric: 'android_binder',
        spec: SPEC,
        path: ['android_binder', 'unaggregated_txn_breakdown'],
      },
    ];
  }

  async onTraceLoad(ctx: Trace): Promise<void> {
    const e = ctx.engine;
    await e.query(`include perfetto module android.binder;
                     INCLUDE PERFETTO MODULE intervals.overlap;`);

    const getInterfaceSource = `SELECT DISTINCT interface AS interface_name FROM android_binder_txns WHERE aidl_name IS NOT NULL ORDER BY interface;`;
    const result = await e.query(getInterfaceSource);
    const interfaces = result.iter({interface_name: STR});

    for (let it = interfaces; it.valid(); it.next()) {
      const interfaceName = it.interface_name;

      const interfaceTrackSource = `
SELECT ts, dur, name FROM
(
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, '${interfaceName}' || ' txns count' || ': ' || value AS name
FROM
  intervals_overlap_count
!((SELECT client_ts AS ts, client_dur AS dur FROM android_binder_txns WHERE aidl_name IS NOT NULL AND interface = '${interfaceName}'), ts, dur)) WHERE value != 0
        `;

      const trackName = `Interface ${interfaceName}`;
      const trackId = `interface/${interfaceName}`;

      const interfaceTrack = await this.loadHalTrack(
        ctx,
        interfaceTrackSource,
        trackId,
        trackName,
      );

      // Get unique nodes for this camera
      const getAidlSource = `
    SELECT DISTINCT aidl_name
    FROM android_binder_txns
    WHERE interface = '${interfaceName}'
    ORDER BY aidl_name;
  `;
      const aidlResult = await e.query(getAidlSource);
      const aidlNames = aidlResult.iter({aidl_name: STR});

      // Create a track for each node
      for (let aidlIt = aidlNames; aidlIt.valid(); aidlIt.next()) {
        const aidlName = aidlIt.aidl_name;

        // Create node track
        const aidlNameSource = `
SELECT ts, dur, name FROM (
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, '${aidlName}' || ' txns count' || ' : ' || value AS name
FROM
  intervals_overlap_count
    !((SELECT client_ts AS ts, client_dur AS dur FROM android_binder_txns WHERE interface = '${interfaceName}' AND aidl_name = '${aidlName}'),
      ts,
dur)) WHERE value != 0
    `;

        const aidlNameTrack = await this.loadHalTrack(
          ctx,
          aidlNameSource,
          `aidl/${trackId}/${aidlName}`,
          `${aidlName}`,
        );

        // Get unique port groups for this node
        const getClientSource = `
      SELECT DISTINCT client_process
      FROM android_binder_txns
      WHERE aidl_name = '${aidlName}'
      ORDER BY client_process;
    `;
        const clientResult = await e.query(getClientSource);
        const clientProcesses = clientResult.iter({client_process: STR});

        // Create a track for each port group
        for (
          let clientIt = clientProcesses;
          clientIt.valid();
          clientIt.next()
        ) {
          const clientProcess = clientIt.client_process;

          // Create port group track
          const clientSource = `
SELECT ts, dur, name FROM (
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, 'client: ' || '${clientProcess}' || ' txns count' || ' : ' || value AS name
FROM
  intervals_overlap_count
!((SELECT client_ts AS ts, client_dur AS dur FROM android_binder_txns WHERE interface = '${interfaceName}' AND aidl_name = '${aidlName}' AND client_process = '${clientProcess}'),
      ts,
dur)) WHERE value != 0
      `;

          const clientTrack = await this.loadHalTrack(
            ctx,
            clientSource,
            `client/${trackId}/${aidlName}/${clientProcess}`,
            `client: ${clientProcess}`,
          );

          // // server
          const getServerSource = `
      SELECT DISTINCT server_process
      FROM android_binder_txns
      WHERE aidl_name = '${aidlName}'
      ORDER BY server_process;
    `;
          const serverResult = await e.query(getServerSource);
          const serverProcesses = serverResult.iter({server_process: STR});

          // Create a track for each port group
          for (
            let serverIt = serverProcesses;
            serverIt.valid();
            serverIt.next()
          ) {
            const serverProcess = serverIt.server_process;

            // Create port group track
            const serverSource = `
SELECT ts, dur, name FROM (
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, 'server: ' || '${serverProcess}' || ' txns count' || ' : ' || value AS name
FROM
  intervals_overlap_count
!((SELECT client_ts AS ts, client_dur AS dur FROM android_binder_txns WHERE interface = '${interfaceName}' AND aidl_name = '${aidlName}' AND client_process = '${clientProcess}' AND server_process = '${serverProcess}'),
      ts,
dur)) WHERE value != 0
      `;

            const serverTrack = await this.loadHalTrack(
              ctx,
              serverSource,
              `server/${trackId}/${aidlName}/${clientProcess}/${serverProcess}`,
              `server: ${serverProcess}`,
            );

            // Add port group track as child of node track
            clientTrack.addChildLast(serverTrack);
          }

          // Add port group track as child of node track
          aidlNameTrack.addChildLast(clientTrack);
        }

        // Add node track as child of camera track
        interfaceTrack.addChildLast(aidlNameTrack);
      }

      // Add the camera track (with all its subtracks) to workspace
      ctx.workspace.addChildInOrder(interfaceTrack);
    }
  }

  private async loadHalTrack(
    ctx: Trace,
    sqlSource: string,
    uri: string,
    title: string,
  ): Promise<TrackNode> {
    const track = await createQuerySliceTrack({
      trace: ctx,
      uri,
      data: {
        sqlSource,
        columns: ['ts', 'dur', 'name'],
      },
    });
    ctx.tracks.registerTrack({
      uri,
      title,
      track,
    });
    // Needs a sort order lower than 'Ftrace Events' so that it is prioritized in the UI.
    return new TrackNode({title, uri, sortOrder: -6});
  }
}
