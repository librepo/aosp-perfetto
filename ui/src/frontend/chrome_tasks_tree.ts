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
import {EngineProxy, LONG, NUM, STR} from '../common/plugin_api';

import {Anchor} from './anchor';
import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';
import {focusHorizontalRange, verticalScrollToTrack} from './scroll_helper';
import {asTPTimestamp, TPTimestamp} from './sql_types';
import {LazyTreeNode, LazyTreeNodeAttrs, Tree} from './widgets/tree';

interface SliceReferenceAttrs {
  readonly name: string;
  readonly id: number;
  readonly trackId: number;
  readonly ts: TPTimestamp;
  readonly dur: bigint;
}

export class SliceReference implements m.ClassComponent<SliceReferenceAttrs> {
  view(vnode: m.Vnode<SliceReferenceAttrs>) {
    return m(
        Anchor,
        {
          icon: 'open_in_new',
          onclick: () => {
            const uiTrackId =
                globals.state.uiTrackIdByTraceTrackId[vnode.attrs.trackId];
            if (uiTrackId === undefined) return;
            verticalScrollToTrack(uiTrackId, true);
            focusHorizontalRange(
                vnode.attrs.ts, vnode.attrs.ts + vnode.attrs.dur);
            globals.makeSelection(Actions.selectChromeSlice(
                {id: vnode.attrs.id, trackId: uiTrackId, table: 'slice'}));
          },
        },
        vnode.attrs.name);
  }
}

interface ChromeTasksTreeTabConfig {}

interface ChromeTask {
  id: number;
  name: string;
  ts: TPTimestamp;
  dur: bigint;
  trackId: number;
  threadName: string;
  tid: number;
  processName: string;
  pid: number;
  descendantTaskCount: number;
  descendantTaskDur: number;
  engine: EngineProxy;
}

async function getChromeTasks(
    engine: EngineProxy, parentId?: number): Promise<ChromeTask[]> {
  const parentFilter = parentId === undefined ? 'IS NULL' : `= ${parentId}`;
  const queryRes = await engine.query(`
    SELECT import('chrome.tasks');

    SELECT
      id,
      name,
      ts,
      dur,
      track_id as trackId,
      thread_name as threadName,
      tid as tid,
      process_name as processName,
      pid as pid,
      CHROME_DESCENDANT_TASK_COUNT(id) as descendantTaskCount,
      CHROME_DESCENDANT_TASK_DUR(id) as descendantTaskDur
    FROM chrome_tasks
    WHERE parent_task_id ${parentFilter}
    ORDER BY descendantTaskCount DESC
    LIMIT 50
  `);
  const it = queryRes.iter({
    id: NUM,
    name: STR,
    ts: LONG,
    dur: LONG,
    trackId: NUM,
    threadName: STR,
    tid: NUM,
    processName: STR,
    pid: NUM,
    descendantTaskCount: NUM,
    descendantTaskDur: NUM,
  });

  const result: ChromeTask[] = [];
  for (; it.valid(); it.next()) {
    result.push({
      id: it.id,
      name: it.name,
      ts: asTPTimestamp(it.ts),
      dur: it.dur,
      trackId: it.trackId,
      threadName: it.threadName,
      tid: it.tid,
      processName: it.processName,
      pid: it.pid,
      descendantTaskCount: it.descendantTaskCount,
      descendantTaskDur: it.descendantTaskDur,
      engine,
    });
  }
  return result;
}

function renderChromeTask(task: ChromeTask): m.Child {
  const dur = `${(Number(task.dur) / 1e6).toFixed(1)} ms`;
  const descendantsDur = `${(task.descendantTaskDur / 1e6).toFixed(1)} ms`;
  const attrs: LazyTreeNodeAttrs = {
    left: m(SliceReference, task),
    right: `runtime: ${dur} | descendants: ${task.descendantTaskCount} (${
        descendantsDur}) | ${task.processName} ${task.pid}:${task.threadName} ${
        task.tid}`,
    fetchData: async () => {
      const children = await getChromeTasks(task.engine, task.id);
      return () => {
        const result: m.Children = children.map(renderChromeTask);
        return result;
      };
    },
  };
  return m(LazyTreeNode, attrs);
}

export class ChromeTasksTreeTab extends BottomTab<ChromeTasksTreeTabConfig> {
  static readonly kind = 'org.perfetto.ChromeTasksTreeTab';

  rootTasks?: ChromeTask[];

  static create(args: NewBottomTabArgs): ChromeTasksTreeTab {
    return new ChromeTasksTreeTab(args);
  }

  async load() {
    this.rootTasks = await getChromeTasks(this.engine, undefined);
    globals.rafScheduler.scheduleFullRedraw();
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.load();
  }

  getTitle() {
    return 'Chrome Tasks';
  }

  renderTabContents(): m.Child {
    if (this.rootTasks === undefined) {
      return m('h2', 'Loading');
    }
    const nodes = this.rootTasks.map(renderChromeTask);
    return m(Tree, nodes);
  }

  viewTab() {
    // TODO(altimin): Create a reusable component for showing the header and
    // differentiate between "Current Selection" and "Pinned" views.
    return m(
        'div.details-panel',
        m('header.overview', m('span', 'Chrome Tasks')),
        this.renderTabContents());
  }

  isLoading() {
    return this.rootTasks === undefined;
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(ChromeTasksTreeTab);
