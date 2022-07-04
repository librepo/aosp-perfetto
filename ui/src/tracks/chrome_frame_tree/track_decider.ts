import {v4 as uuidv4} from 'uuid';

import {Actions, AddTrackArgs, DeferredAction} from '../../common/actions';
import {Engine} from '../../common/engine';
import {NUM, NUM_NULL, STR} from '../../common/query_result';
import {PrimaryTrackSortKey} from '../../common/state';
import {fromNs} from '../../common/time';
import {globals as frontendGlobals} from '../../frontend/globals';
import {NULL_TRACK_KIND} from '../null_track';

import {
  FrameTreeNode,
  FrameTreeNodes,
  Navigation,
  Navigations,
  RenderFrameHost,
  RenderFrameHostId,
  RenderFrameHosts
} from './common';
import {
  FrameTreeNodeSliceTrack,
  NavigationSliceTrack,
  RenderFrameHostSliceTrack
} from './frontend';


type Result = {
  tracksToAdd: AddTrackArgs[],
  trackGroupToAdd: DeferredAction[],
}

async function buildFrameTreeNodes(engine: Engine):
    Promise<FrameTreeNodes> {
      const frameTreeNodes: FrameTreeNodes = {};

      const query = await engine.query(`
    select
      ts as ts,
      dur as dur,
      slice_id as sqlSliceId,
      track_id as sqlTrackId,
      EXTRACT_ARG(
        arg_set_id, 
        'debug.frame_tree_node_when_created.frame_type'
      ) as frameType,
      EXTRACT_ARG(
        arg_set_id, 
        'debug.frame_tree_node_when_created.frame_tree_node_id'
      ) as frameTreeNodeId,
      EXTRACT_ARG(
        arg_set_id, 
        'debug.frame_tree_node_when_created.parent_render_frame_host_id.process_id'
      ) as parentRfhProcessId,
      EXTRACT_ARG(
        arg_set_id,
        'debug.frame_tree_node_when_created.parent_render_frame_host_id.routing_id'
      ) as parentRfhRoutingId 
    from slice
    where name="FrameTreeNode"
    `);

      const it = query.iter({
        ts: NUM,
        dur: NUM,
        sqlSliceId: NUM,
        sqlTrackId: NUM,
        frameType: STR,
        frameTreeNodeId: NUM,
        parentRfhProcessId: NUM_NULL,
        parentRfhRoutingId: NUM_NULL,
      });

      for (; it.valid(); it.next()) {
        const parentRfhId =
            it.parentRfhProcessId !== null && it.parentRfhRoutingId !== null ?
            new RenderFrameHostId(
                it.parentRfhProcessId, it.parentRfhRoutingId) :
            undefined;
        frameTreeNodes[it.frameTreeNodeId] = {
          ts: fromNs(it.ts),
          dur: fromNs(it.dur),
          frameTreeNodeId: it.frameTreeNodeId,
          type: it.frameType,
          sqlSliceId: it.sqlSliceId,
          sqlTrackId: it.sqlTrackId,
          parentRenderFrameHostId: parentRfhId,
          associatedRenderFrameHosts: [],
          navigations: [],
          isCollapsed: true,
          isHidden: true,
          depth: 0,
        };
      }

      return frameTreeNodes;
    }

async function buildRenderFrameHosts(
    engine: Engine, frameTreeNodes: FrameTreeNodes):
    Promise<RenderFrameHosts> {
      const renderFrameHosts: RenderFrameHosts = {};

      const query = await engine.query(`
    select
      ts as ts,
      dur as dur,
      slice_id as sqlSliceId,
      track_id as sqlTrackId,
      EXTRACT_ARG(
        arg_set_id,
        'debug.render_frame_host_when_created.render_frame_host_id.process_id'
      ) as processId,
      EXTRACT_ARG(
        arg_set_id, 
        'debug.render_frame_host_when_created.render_frame_host_id.routing_id'
      ) as routingId,
      EXTRACT_ARG(
        arg_set_id,
        'debug.render_frame_host_when_created.frame_tree_node_id'
      ) as frameTreeNodeId 
    from slice
    where name="RenderFrameHostImpl"
    `);

      const it = query.iter({
        ts: NUM,
        dur: NUM,
        sqlSliceId: NUM,
        sqlTrackId: NUM,
        processId: NUM,
        routingId: NUM,
        frameTreeNodeId: NUM,
      });

      for (; it.valid(); it.next()) {
        const rfhId = new RenderFrameHostId(it.processId, it.routingId);

        const ftn = frameTreeNodes[it.frameTreeNodeId];
        const rfh: RenderFrameHost = {
          ts: fromNs(it.ts),
          dur: fromNs(it.dur),
          id: rfhId,
          sqlSliceId: it.sqlSliceId,
          sqlTrackId: it.sqlTrackId,
          frameTreeNode: ftn,
          childFrames: [],
          isCollapsed: true,
          isHidden: true,
          depth: 0,
        };
        renderFrameHosts[rfhId.ToString()] = rfh;
        if (ftn !== undefined) ftn.associatedRenderFrameHosts.push(rfh);
      }

      return renderFrameHosts;
    }

async function buildNavigations(
    engine: Engine, frameTreeNodes: FrameTreeNodes) {
  const navigations: Navigations = {};

  const query = await engine.query(`
  select
    ts as ts,
    dur as dur,
    slice_id as sqlSliceId,
    track_id as sqlTrackId,
    EXTRACT_ARG(
      arg_set_id,
      'debug.navigation_request.navigation_id'
    ) as navigationId,
    EXTRACT_ARG(
      arg_set_id,
      'debug.navigation_request.frame_tree_node.frame_tree_node_id'
    ) as frameTreeNodeId,
    EXTRACT_ARG(
      arg_set_id,
      'debug.navigation_request.navigation_type'
    ) as type
  from slice
  where name="NavigationRequest"
  `);

  const it = query.iter({
    ts: NUM,
    dur: NUM,
    sqlSliceId: NUM,
    sqlTrackId: NUM,
    navigationId: NUM,
    frameTreeNodeId: NUM,
    type: STR,
  });

  for (; it.valid(); it.next()) {
    const ftn = frameTreeNodes[it.frameTreeNodeId];
    const navigation: Navigation = {
      navigationId: it.navigationId,
      frameTreeNode: ftn,
      type: it.type,

      ts: fromNs(it.ts),
      dur: fromNs(it.dur),
      sqlSliceId: it.sqlSliceId,
      sqlTrackId: it.sqlTrackId,
      isCollapsed: true,
      isHidden: true,
      depth: 0,
    };
    ftn.navigations.push(navigation);
    navigations[it.navigationId] = navigation;
  }

  return navigations;
}


export async function decideChromeFrameTreeTracks(
    engine: Engine): Promise<Result> {
  const result: Result = {
    tracksToAdd: [],
    trackGroupToAdd: [],
  };

  const frameTreeNodes = await buildFrameTreeNodes(engine);
  const renderFrameHosts = await buildRenderFrameHosts(engine, frameTreeNodes);
  const navigations = await buildNavigations(engine, frameTreeNodes);

  for (const ftn of Object.values(frameTreeNodes)) {
    if (ftn.parentRenderFrameHostId !== undefined) {
      ftn.parentRenderFrameHost =
          renderFrameHosts[ftn.parentRenderFrameHostId.ToString()];
    }

    if (ftn.parentRenderFrameHost !== undefined) {
      ftn.parentRenderFrameHost.childFrames.push(ftn);
    }
  }

  const trackGroup = uuidv4();
  const summaryTrackId = uuidv4();
  result.tracksToAdd.push({
    id: summaryTrackId,
    engineId: engine.id,
    kind: NULL_TRACK_KIND,
    trackSortKey: PrimaryTrackSortKey.NULL_TRACK,
    name: `Chrome Frame Tree`,
    trackGroup: undefined,
    config: {},
  });

  result.trackGroupToAdd.push(Actions.addTrackGroup({
    engineId: engine.id,
    summaryTrackId: summaryTrackId,
    name: `Chrome frame tree`,
    id: trackGroup,
    collapsed: true,
  }));

  const visitRenderFrameHost = (rfh: RenderFrameHost, depth: number) => {
    rfh.depth = depth;

    result.tracksToAdd.push({
      id: uuidv4(),
      engineId: engine.id,
      kind: RenderFrameHostSliceTrack.kind,
      trackSortKey: PrimaryTrackSortKey.ORDINARY_TRACK,
      name: `RenderFrameHost (id={${rfh.id.processId}, ${rfh.id.routingId}})`,
      trackGroup,
      config: {
        renderFrameHostId: rfh.id.ToString(),
      }
    });
    for (const frame of rfh.childFrames) {
      visitFrameTreeNode(frame, depth + 1);
    }
  };

  const visitNavigation =
      (navigation: Navigation, depth: number) => {
        navigation.depth = depth;
        result.tracksToAdd.push({
          id: uuidv4(),
          engineId: engine.id,
          kind: NavigationSliceTrack.kind,
          trackSortKey: PrimaryTrackSortKey.ORDINARY_TRACK,
          name: `Navigation (id=${navigation.navigationId})`,
          trackGroup,
          config: {
            navigationId: navigation.navigationId,
          }
        });
      }

  const visitFrameTreeNode = (ftn: FrameTreeNode, depth: number) => {
    ftn.depth = depth;
    result.tracksToAdd.push({
      id: uuidv4(),
      engineId: engine.id,
      kind: FrameTreeNodeSliceTrack.kind,
      name: `${ftn.type} (id=${ftn.frameTreeNodeId})`,
      trackSortKey: PrimaryTrackSortKey.ORDINARY_TRACK,
      trackGroup,
      config: {
        frameTreeNodeId: ftn.frameTreeNodeId,
      }
    });

    for (const navigation of ftn.navigations) {
      visitNavigation(navigation, depth + 1);
    }

    for (const rfh of ftn.associatedRenderFrameHosts) {
      visitRenderFrameHost(rfh, depth + 1);
    }
  };

  Object.values(frameTreeNodes)
      .filter(ftn => ftn.parentRenderFrameHost === undefined)
      .map(ftn => {
        visitFrameTreeNode(ftn, 0);
        ftn.isHidden = false;
      });

  frontendGlobals.frontendLocalState.chromeFrameTreeState.frameTreeNodes =
      frameTreeNodes;
  frontendGlobals.frontendLocalState.chromeFrameTreeState.renderFrameHosts =
      renderFrameHosts;
  frontendGlobals.frontendLocalState.chromeFrameTreeState.navigations =
      navigations;
  return result;
}
