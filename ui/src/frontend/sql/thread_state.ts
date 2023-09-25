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
import {Duration, duration, time} from '../../base/time';
import {LONG, NUM_NULL, STR, STR_NULL} from '../../common/query_result';
import {EngineProxy} from '../../public';
import {TreeNode} from '../../widgets/tree';
import {Utid} from '../sql_types';

class Node {
  parent?: Node;
  filter?: string;
  children: Map<string, Node>;
  dur: duration;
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

  addDuration(dur: duration) {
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
    engine: EngineProxy, ts: time, dur: duration, utid: Utid):
    Promise<ThreadStateBreakdown> {
  const query = await engine.query(`
    SELECT import('common.thread_states');

    SELECT
      state,
      raw_state as rawState,
      cpu_type as cpuType,
      cpu,
      blocked_function as blockedFunction,
      dur
    FROM get_thread_state_summary_for_interval(${ts}, ${dur}, ${utid})
  `);
  const it = query.iter({
    state: STR,
    rawState: STR,
    cpuType: STR_NULL,
    cpu: NUM_NULL,
    blockedFunction: STR_NULL,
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
    if (it.blockedFunction !== null) {
      currentNode = currentNode.getChild(
          `${it.blockedFunction}`,
          `blocked_function = ${sqliteString(it.blockedFunction)}`);
    }
    currentNode.addDuration(it.dur);
  }
  return {
    root,
  };
}

function renderChildren(node: Node, totalDur: duration): m.Child[] {
  const res = Array.from(node.children.entries())
                  .map(([name, child]) => renderNode(child, name, totalDur));
  return res;
}

function renderNode(node: Node, name: string, totalDur: duration): m.Child {
  const durPercent = 100. * Number(node.dur) / Number(totalDur);
  return m(
      TreeNode,
      {
        left: name,
        right: `${Duration.humanise(node.dur)} (${durPercent.toFixed(2)}%)`,
        startsCollapsed: node.startsCollapsed,
      },
      renderChildren(node, totalDur));
}

interface ThreadStateBreakdownTreeNodeAttrs {
  dur: duration;
  data: ThreadStateBreakdown;
}

// A tree node that displays a nested breakdown a time interval by thread state.
export class ThreadStateBreakdownTreeNode implements
    m.ClassComponent<ThreadStateBreakdownTreeNodeAttrs> {
  view({attrs}: m.Vnode<ThreadStateBreakdownTreeNodeAttrs>): m.Child[] {
    return renderChildren(attrs.data.root, attrs.dur);
  }
}
