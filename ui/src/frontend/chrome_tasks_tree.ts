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

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {globals} from './globals';
import { EngineProxy, NUM, STR } from '../common/plugin_api';
import { LazyTreeNode, LazyTreeNodeAttrs, Tree } from './widgets/tree';

interface ChromeTasksTreeTabConfig {
}

interface ChromeTask {
  id: number;
  name: string;
  descendantTaskCount: number;
  descendantTaskDur: number;
  engine: EngineProxy;
}

async function getChromeTasks(engine: EngineProxy, parentId?: number): Promise<ChromeTask[]> {
  const parentFilter = parentId === undefined ? 'IS NULL' : `= ${parentId}`;
  const it = engine.query(`
    SELECT import('chrome.chrome_tasks');

    SELECT
      id,
      name,
      DESCENDANT_CHROME_TASK_COUNT(id) as descendantTaskCount,
      DESCENDANT_CHROME_TASK_DUR(id) as descendantTaskDur
    FROM chrome_tasks
    WHERE parent_task_id ${parentFilter}
    ORDER BY descendantTaskCount DESC
  `).iter({
    id: NUM,
    name: STR,
    descendantTaskCount: NUM,
    descendantTaskDur: NUM,
  });

  const result: ChromeTask[] = [];
  for (; it.valid(); it.next()) {
    result.push({
      id: it.id,
      name: it.name,
      descendantTaskCount: it.descendantTaskCount,
      descendantTaskDur: it.descendantTaskDur,
      engine,
    });
  }
  return result;
}

function renderChromeTask(task: ChromeTask): m.Child {
  const attrs: LazyTreeNodeAttrs = {
    left: task.name,
    right: `${task.descendantTaskCount} descendants (${(task.descendantTaskDur / 1e6).toFixed(1)} ms)`,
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
