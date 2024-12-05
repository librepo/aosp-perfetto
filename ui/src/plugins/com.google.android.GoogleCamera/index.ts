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

import {NUM, STR} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {Trace} from '../../public/trace';
import {PerfettoPlugin} from '../../public/plugin';
import * as cameraConstants from './googleCameraConstants';
import {TrackNode} from '../../public/workspace';

export default class implements PerfettoPlugin {
  static readonly id = 'com.google.android.GoogleCamera';
  async onTraceLoad(ctx: Trace): Promise<void> {
    ctx.commands.registerCommand({
      id: 'com.google.android.GoogleCamera#LoadGoogleCameraStartupView',
      name: 'Load google camera startup view',
      callback: () => {
        this.loadGCAStartupView(ctx);
      },
    });

    ctx.commands.registerCommand({
      id: 'com.google.android.GoogleCamera#PinCameraRelatedTracks',
      name: 'Pin camera related tracks',
      callback: (trackNames) => {
        trackNames = prompt(
          'List of additional track names that you would like to pin separated by commas',
          '',
        );
        const trackNameList = trackNames.split(',').map(function (
          item: string,
        ) {
          return item.trim();
        });
        this.pinTracks(ctx, trackNameList);
      },
    });

    const e = ctx.engine;
    await e.query(`include perfetto module android.camera_hal;
                     INCLUDE PERFETTO MODULE intervals.overlap;
`);

    const getCameraIdsSource = `SELECT DISTINCT cam_id FROM _lyric_graph_slices ORDER BY cam_id;`;
    const result = await e.query(getCameraIdsSource);
    const camIds = result.iter({cam_id: NUM});

    for (let it = camIds; it.valid(); it.next()) {
      const camId = it.cam_id;

      const cameraTrackSource = `
SELECT ts, dur, name FROM
(
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, 'Camera ' || ${camId} || ' frame count' || ':' || value AS name
FROM
  intervals_overlap_count
!((SELECT ts, dur FROM _lyric_graph_slices WHERE cam_id = ${camId}), ts, dur)) WHERE value != 0
        `;

      const trackName = `Camera ${camId}`;
      const trackId = `/camera_${camId}`;

      const cameraTrack = await this.loadHalTrack(
        ctx,
        cameraTrackSource,
        trackId,
        trackName,
      );

      // Get unique nodes for this camera
      const getNodesSource = `
    SELECT DISTINCT node
    FROM _lyric_graph_slices
    WHERE cam_id = ${camId}
    ORDER BY node;
  `;
      const nodeResult = await e.query(getNodesSource);
      const nodeIds = nodeResult.iter({node: STR});

      // Create a track for each node
      for (let nodeIt = nodeIds; nodeIt.valid(); nodeIt.next()) {
        const node = nodeIt.node;

        // Create node track
        const nodeTrackSource = `
SELECT ts, dur, name FROM (
SELECT value, ts, lead(ts) OVER (ORDER BY ts) - ts AS dur, '${node}' || ' frame count' || ':' || value AS name
FROM
  intervals_overlap_count
    !((SELECT ts, dur FROM _lyric_graph_slices WHERE cam_id = ${camId} AND node = '${node}'),
      ts,
dur)) WHERE value != 0
    `;

        const nodeTrack = await this.loadHalTrack(
          ctx,
          nodeTrackSource,
          `${trackId}/${node}`,
          `node: ${node}`,
        );

        // Get unique port groups for this node
        const getPortGroupsSource = `
      SELECT DISTINCT port_group
      FROM _lyric_graph_slices
      WHERE cam_id = ${camId} AND node = '${node}'
      ORDER BY port_group;
    `;
        const portGroupResult = await e.query(getPortGroupsSource);
        const portGroups = portGroupResult.iter({port_group: STR});

        // Create a track for each port group
        for (let portIt = portGroups; portIt.valid(); portIt.next()) {
          const portGroup = portIt.port_group;

          // Create port group track
          const portTrackSource = `
        SELECT
          ts,
          dur,
          'Frame ' || frame_number AS name
        FROM _lyric_graph_slices
        WHERE cam_id = ${camId} AND node = '${node}' AND port_group = '${portGroup}'
        ORDER BY ts
      `;

          const portTrack = await this.loadHalTrack(
            ctx,
            portTrackSource,
            `${trackId}/${node}/${portGroup}`,
            `portGroup: ${portGroup}`,
          );

          // Add port group track as child of node track
          nodeTrack.addChildLast(portTrack);
        }

        // Add node track as child of camera track
        cameraTrack.addChildLast(nodeTrack);
      }

      // Add the camera track (with all its subtracks) to workspace
      ctx.workspace.addChildInOrder(cameraTrack);
    }
  }

  private loadGCAStartupView(ctx: Trace) {
    this.pinTracks(ctx, cameraConstants.MAIN_THREAD_TRACK);
    this.pinTracks(ctx, cameraConstants.STARTUP_RELATED_TRACKS);
  }

  private pinTracks(ctx: Trace, trackNames: ReadonlyArray<string>) {
    ctx.workspace.flatTracks.forEach((track) => {
      trackNames.forEach((trackName) => {
        if (track.title.match(trackName)) {
          track.pin();
        }
      });
    });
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
