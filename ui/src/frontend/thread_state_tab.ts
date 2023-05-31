// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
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

import {Actions} from '../common/actions';
import {EngineProxy} from '../common/engine';
import {LONG, NUM, NUM_NULL, STR_NULL} from '../common/query_result';

import {Anchor} from './anchor';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';
import {scrollToTrackAndTs} from './scroll_helper';
import {
  asThreadStateSqlId,
  asTPTimestamp,
  asUtid,
  ThreadStateSqlId,
  TPTimestamp,
  Utid
} from './sql_types';
import {getThreadState, ThreadState, threadStateToDict} from './thread_state';
import {renderDict} from './value';
import {LazyTreeNode, LazyTreeNodeAttrs, Tree} from './widgets/tree';

interface ThreadStateReferenceAttrs {
  readonly name: string;
  readonly id: ThreadStateSqlId;
  readonly utid: Utid;
  readonly ts: TPTimestamp;
  readonly dur: bigint;

  // Default: false.
  readonly selectOnClick?: boolean;
}

export class ThreadStateReference implements
    m.ClassComponent<ThreadStateReferenceAttrs> {
  view(vnode: m.Vnode<ThreadStateReferenceAttrs>) {
    return m(
        Anchor,
        {
          icon: 'open_in_new',
          onclick: () => {
            let trackId: string|number|undefined;
            for (const track of Object.values(globals.state.tracks)) {
              if (track.kind === 'ThreadStateTrack' &&
                  (track.config as {utid: number}).utid === vnode.attrs.utid) {
                trackId = track.id;
              }
            }

            if (!trackId) return;

            if (vnode.attrs.selectOnClick === true) {
              globals.makeSelection(Actions.selectThreadState({
                id: vnode.attrs.id,
                trackId: trackId.toString(),
              }));
            }
            scrollToTrackAndTs(trackId, vnode.attrs.ts, true);
          },
        },
        vnode.attrs.name);
  }
}

interface ThreadStateBlock {
  engine: EngineProxy;
  id: ThreadStateSqlId;
  parentId?: ThreadStateSqlId;
  utid: Utid;
  ts: TPTimestamp;
  dur: bigint;
  threadName?: string;
  tid?: number;
  processName?: string;
  pid?: number;
}

async function getThreadStateBlock(engine: EngineProxy, id: ThreadStateSqlId):
    Promise<ThreadStateBlock|undefined> {
  const query = await engine.query(`
    select import('common.thread_states');

    select
      block.id,
      parent_id as parentId,
      ts,
      dur,
      utid,
      thread.name as threadName,
      thread.tid,
      process.name as processName,
      process.pid
    FROM THREAD_STATE_BLOCK(${id}) block
    JOIN thread USING (utid)
    JOIN process USING (upid)
  `);
  const it = query.iter({
    id: NUM,
    parentId: NUM_NULL,
    ts: LONG,
    dur: LONG,
    utid: NUM,
    threadName: STR_NULL,
    tid: NUM_NULL,
    processName: STR_NULL,
    pid: NUM_NULL,
  });

  if (!it.valid()) {
    return undefined;
  }
  return {
    engine, id: asThreadStateSqlId(it.id),
        parentId: asThreadStateSqlId(it.parentId ?? undefined),
        utid: asUtid(it.utid), ts: asTPTimestamp(it.ts), dur: it.dur,
        threadName: it.threadName ?? undefined, tid: it.tid ?? undefined,
        processName: it.processName ?? undefined, pid: it.pid ?? undefined,
  }
}

function renderThreadStateBlock(block: ThreadStateBlock): m.Child {
  const name =
      `${block.processName} ${block.pid}:${block.threadName} ${block.tid}`;
  const dur = `${(Number(block.dur) / 1e6).toFixed(1)} ms`;
  const parentId = block.parentId;
  const attrs: LazyTreeNodeAttrs = {
    left: m(ThreadStateReference, {
      name,
      id: block.id,
      ts: block.ts,
      dur: block.dur,
      utid: block.utid,
    }),
    right: dur,
    fetchData: parentId === undefined ?
        undefined :
        async () => {
          const parent = await getThreadStateBlock(block.engine, parentId);
          return () => {
            if (parent === undefined) {
              return [];
            }
            return [
              renderThreadStateBlock(parent),
            ];
          };
        },
  };
  return m(LazyTreeNode, attrs);
}

interface ThreadStateTabConfig {
  // Id into |thread_state| sql table.
  readonly id: ThreadStateSqlId;
}

export class ThreadStateTab extends BottomTab<ThreadStateTabConfig> {
  static readonly kind = 'org.perfetto.ThreadStateTab';

  state?: ThreadState;
  block?: ThreadStateBlock;
  loaded: boolean = false;

  static create(args: NewBottomTabArgs): ThreadStateTab {
    return new ThreadStateTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.load();
  }

  async load() {
    this.state = await getThreadState(this.engine, this.config.id);
    this.loaded = true;
    globals.rafScheduler.scheduleFullRedraw();

    this.block = await getThreadStateBlock(this.engine, this.config.id);
    globals.rafScheduler.scheduleFullRedraw();
  }

  getTitle() {
    // TODO(altimin): Support dynamic titles here.
    return 'Current Selection';
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    if (!this.state) {
      return m('h2', `Thread state ${this.config.id} does not exist`);
    }
    return renderDict(threadStateToDict(this.state));
  }

  viewTab() {
    // TODO(altimin): Create a reusable component for showing the header and
    // differentiate between "Current Selection" and "Pinned" views.
    return m(
        'div.details-panel',
        m('header.overview', m('span', 'Thread State')),
        m('.details-table-multicolumn', [
          m('.half-width-panel', this.renderTabContents()),
          m('.half-width-panel',
            this.block ? m(Tree, renderThreadStateBlock(this.block)) :
                         'Loading'),
        ]));
  }

  isLoading() {
    return this.state === undefined;
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(ThreadStateTab);