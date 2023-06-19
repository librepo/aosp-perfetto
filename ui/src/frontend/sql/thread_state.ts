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

import {sqliteString} from '../../base/string_utils';
import {EngineProxy} from '../../common/plugin_api';
import {LONG, NUM_NULL, STR, STR_NULL} from '../../common/query_result';
import {formatDurationShort, TPDuration, TPTime} from '../../common/time';
import {Utid} from '../sql_types';
import {TreeNode} from '../widgets/tree';

class Node {
  parent?: Node;
  filter?: string;
  children: Map<string, Node>;
  dur: TPDuration;
  startsCollapsed: boolean = true;

  constructor(parent?: Node, filter?: string) {
    this.parent = parent;
    this.filter = filter;
    this.children = new Map();
    this.dur = 0n;
  }

  getChild(name: string, filter: string) {
    let child = this.children.get(name);
    if (!child) {
      child = new Node(this, filter);
      this.children.set(name, child);
    }
    return child;
  }

  addDuration(dur: TPDuration) {
    let node: Node|undefined = this;
    while (node !== undefined) {
      node.dur += dur;
      node = node.parent;
    }
  }
}

export interface ThreadStateBreakdown {
  root: Node;
}

export async function getThreadStateSummary(
    engine: EngineProxy, ts: TPTime, dur: TPDuration, utid: Utid):
    Promise<ThreadStateBreakdown> {
  const query = await engine.query(`
    SELECT import('common.thread_states');

    SELECT
      state,
      raw_state as rawState,
      cpu_type as cpuType,
      cpu,
      dur
    FROM get_thread_state_summary_for_interval(${ts}, ${dur}, ${utid})
  `);
  const it = query.iter({
    state: STR,
    rawState: STR,
    cpuType: STR_NULL,
    cpu: NUM_NULL,
    dur: LONG,
  });
  const root = new Node();
  for (; it.valid(); it.next()) {
    let currentNode = root;
    currentNode =
        currentNode.getChild(it.state, `state = ${sqliteString(it.rawState)}`);
    if (it.cpuType !== null) {
      currentNode = currentNode.getChild(
          it.cpuType, `GUESS_CPU_SIZE(cpu) = ${sqliteString(it.cpuType)}`);
    }
    if (it.cpu !== null) {
      currentNode = currentNode.getChild(`CPU ${it.cpu}`, `cpu = ${it.cpu}`);
    }
    currentNode.addDuration(it.dur);
  }
  return {
    root,
  };
}

interface ThreadStateBreakdownTreeNodeAttrs {
  dur: TPDuration;
  data: ThreadStateBreakdown;
}
;

function renderChildren(node: Node, totalDur: TPDuration): m.Child[] {
  const res = Array.from(node.children.entries())
                  .map(([name, child]) => renderNode(child, name, totalDur));
  return res;
}

function renderNode(node: Node, name: string, totalDur: TPDuration): m.Child {
  const durPercent = 100. * Number(node.dur) / Number(totalDur);
  return m(
      TreeNode,
      {
        left: name,
        right: `${formatDurationShort(node.dur)} (${durPercent.toFixed(2)}%)`,
        startsCollapsed: node.startsCollapsed,
      },
      ...renderChildren(node, totalDur));
}

export class ThreadStateBreakdownTreeNode implements
    m.ClassComponent<ThreadStateBreakdownTreeNodeAttrs> {
  view({attrs}: m.Vnode<ThreadStateBreakdownTreeNodeAttrs>): m.Child[] {
    return renderChildren(attrs.data.root, attrs.dur);
  }
}
