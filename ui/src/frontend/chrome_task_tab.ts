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
import {
  ChromeTask,
  getChromeTask,
  getChromeTasks,
  renderChromeTask
} from './chrome_tasks_tree';
import {globals} from './globals';
import {Tree, TreeNode} from './widgets/tree';

interface ChromeTaskTabConfig {
  id: number;
}

export class ChromeTaskTab extends BottomTab<ChromeTaskTabConfig> {
  static readonly kind = 'org.perfetto.ChromeTaskTab';

  self?: ChromeTask;
  parentTask?: ChromeTask;
  childTasks?: ChromeTask[];
  loaded: boolean = false;

  static create(args: NewBottomTabArgs): ChromeTaskTab {
    return new ChromeTaskTab(args);
  }

  async load() {
    this.self = await getChromeTask(this.engine, {
      filters: [`id = INTERNAL_GET_ENCLOSING_CHROME_TASK(${this.config.id})`],
    });
    if (!this.self) {
      this.loaded = true;
      return;
    }
    this.parentTask = this.self.parentId === undefined ?
        undefined :
        await getChromeTask(this.engine, {
          filters: [
            `id = ${this.self.parentId}`,
          ],
        });
    this.childTasks = await getChromeTasks(this.engine, {
      filters: [
        `parent_task_id = ${this.self.id}`,
      ],
    });
    this.loaded = true;
    globals.rafScheduler.scheduleFullRedraw();
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.load();
  }

  getTitle() {
    return this.self === undefined ? `Chrome Task` :
                                     `Chrome Task: ${this.self.name}`;
  }

  renderTabContents(): m.Child {
    if (!this.loaded) {
      return m('h2', 'Loading');
    }
    if (this.self === undefined) {
      return m('h2', 'No Chrome task found');
    }
    const parent = this.parentTask === undefined ?
        undefined :
        m(TreeNode,
          {
            left: 'Parent chain',
          },
          renderChromeTask(this.parentTask, 'parent'));
    const childTasks =
        this.childTasks === undefined || this.childTasks.length === 0 ?
        undefined :
        m(
            TreeNode,
            {
              left: 'Child tasks',
            },
            this.childTasks.map(child => renderChromeTask(child, 'children')),
        );
    return m(
        Tree,
        m(TreeNode, {left: 'Name', right: this.self.name}),
        parent,
        childTasks,
    );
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
    return !this.loaded;
  }

  renderTabCanvas(): void {}
}

bottomTabRegistry.register(ChromeTaskTab);
