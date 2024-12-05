import {NUM, STR} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {createQueryCounterTrack} from '../../components/tracks/query_counter_track';
import {Trace} from '../../public/trace';
import {PerfettoPlugin} from '../../public/plugin';
import * as cameraConstants from './googleCameraConstants';
import {TrackNode} from '../../public/workspace';

// SQL Query Templates
const SQL_TEMPLATES = {
  INITIAL_SETUP: `
    include perfetto module android.camera_hal;
    INCLUDE PERFETTO MODULE intervals.overlap;
  `,

  GET_CAMERA_IDS: `
    SELECT DISTINCT cam_id
    FROM _lyric_graph_slices
    ORDER BY cam_id;
  `,

  GET_NODES: (camId: number) => `
    SELECT DISTINCT node
    FROM _lyric_graph_slices
    WHERE cam_id = ${camId}
    ORDER BY node;
  `,

  GET_PORT_GROUPS: (camId: number, node: string) => `
    SELECT DISTINCT port_group
    FROM _lyric_graph_slices
    WHERE cam_id = ${camId} AND node = '${node}'
    ORDER BY port_group;
  `,

  GET_CAMERA_FRAMES: (camId: number) => `
    SELECT
      ts,
      value
    FROM intervals_overlap_count
    !((
      SELECT ts, dur
      FROM _lyric_graph_slices
      WHERE cam_id = ${camId}
    ), ts, dur)
  `,

  GET_NODE_FRAMES: (camId: number, node: string) => `
    SELECT
      ts,
      value
    FROM intervals_overlap_count
    !((
      SELECT ts, dur
      FROM _lyric_graph_slices
      WHERE cam_id = ${camId} AND node = '${node}'
    ), ts, dur)
  `,

  GET_PORT_GROUP_FRAMES: (camId: number, node: string, portGroup: string) => `
    SELECT
      ts,
      dur,
      'Frame ' || frame_number || ' [' || thread_name || ']' AS name
    FROM _lyric_graph_slices
    WHERE cam_id = ${camId}
    AND node = '${node}'
    AND port_group = '${portGroup}'
    ORDER BY ts
  `
};

export default class implements PerfettoPlugin {
  static readonly id = 'com.google.android.GoogleCamera';

  private async createCounterTrack(
    ctx: Trace,
    sqlSource: string,
    uri: string,
    title: string,
  ): Promise<TrackNode> {
    const track = await createQueryCounterTrack({
      trace: ctx,
      uri,
      data: {
        sqlSource,
      },
      columns: {
        ts: 'ts',
        value: 'value'
      }
    });

    ctx.tracks.registerTrack({
      uri,
      title,
      track,
    });

    return new TrackNode({title, uri, sortOrder: -6});
  }

  private async createSliceTrack(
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

    return new TrackNode({title, uri, sortOrder: -6});
  }

  private async buildPortGroupTracks(
    ctx: Trace,
    nodeTrack: TrackNode,
    camId: number,
    node: string,
    baseUri: string
  ): Promise<void> {
    const portGroupResult = await ctx.engine.query(SQL_TEMPLATES.GET_PORT_GROUPS(camId, node));
    const portGroups = portGroupResult.iter({port_group: STR});

    for (let portIt = portGroups; portIt.valid(); portIt.next()) {
      const portGroup = portIt.port_group;
      const portTrackUri = `${baseUri}/${portGroup}`;
      const portTrackSql = SQL_TEMPLATES.GET_PORT_GROUP_FRAMES(camId, node, portGroup);

      const portTrack = await this.createSliceTrack(
        ctx,
        portTrackSql,
        portTrackUri,
        `portGroup: ${portGroup}`
      );
      nodeTrack.addChildLast(portTrack);
    }
  }

  private async buildNodeTracks(
    ctx: Trace,
    cameraTrack: TrackNode,
    camId: number,
    baseUri: string
  ): Promise<void> {
    const nodeResult = await ctx.engine.query(SQL_TEMPLATES.GET_NODES(camId));
    const nodeIds = nodeResult.iter({node: STR});

    for (let nodeIt = nodeIds; nodeIt.valid(); nodeIt.next()) {
      const node = nodeIt.node;
      const nodeTrackUri = `${baseUri}/${node}`;
      const nodeTrackSql = SQL_TEMPLATES.GET_NODE_FRAMES(camId, node);

      const nodeTrack = await this.createCounterTrack(
        ctx,
        nodeTrackSql,
        nodeTrackUri,
        `node: ${node}`
      );
      cameraTrack.addChildLast(nodeTrack);

      // Build port group tracks for this node
      await this.buildPortGroupTracks(ctx, nodeTrack, camId, node, nodeTrackUri);
    }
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

  private loadGCAStartupView(ctx: Trace) {
    this.pinTracks(ctx, cameraConstants.MAIN_THREAD_TRACK);
    this.pinTracks(ctx, cameraConstants.STARTUP_RELATED_TRACKS);
  }

  async onTraceLoad(ctx: Trace): Promise<void> {
    // Register commands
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
        const trackNameList = trackNames.split(',').map((item: string) => item.trim());
        this.pinTracks(ctx, trackNameList);
      },
    });

    // Initialize queries
    await ctx.engine.query(SQL_TEMPLATES.INITIAL_SETUP);

    // Get camera IDs
    const result = await ctx.engine.query(SQL_TEMPLATES.GET_CAMERA_IDS);
    const camIds = result.iter({cam_id: NUM});

    // Process each camera
    for (let it = camIds; it.valid(); it.next()) {
      const camId = it.cam_id;
      const trackId = `/camera_${camId}`;
      const trackName = `Camera ${camId}`;

      // Create main camera track using counter track
      const cameraTrackSql = SQL_TEMPLATES.GET_CAMERA_FRAMES(camId);
      const cameraTrack = await this.createCounterTrack(
        ctx,
        cameraTrackSql,
        trackId,
        trackName
      );

      // Build node tracks hierarchy
      await this.buildNodeTracks(ctx, cameraTrack, camId, trackId);

      // Add the camera track (with all its subtracks) to workspace
      ctx.workspace.addChildInOrder(cameraTrack);
    }
  }
}
