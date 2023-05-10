import m from "mithril";

import { BottomTab, NewBottomTabArgs, bottomTabRegistry } from "./bottom_tab";
import { EngineProxy } from "../common/engine";
import { Tree, TreeNode } from "./widgets/tree";
import { NUM, NUM_NULL, STR } from "../common/query_result";
import { globals } from "./globals";

interface TaskNodeAttrs {
  id: number;
  tasks: Tasks;
  engine: EngineProxy;
}

class Task {
  id: number;
  name: string;
  ts: number;
  dur: number;
  parentTaskId?: number;
  parentTask?: Task;
  children: Task[];

  private cachedSubtreeSize?: number;

  constructor(id: number, name: string, ts: number, dur: number, parentTaskId?: number) {
    this.id = id;
    this.name = name;
    this.ts = ts;
    this.dur = dur;
    this.parentTaskId = parentTaskId;
    this.children = [];
  }

  get subtreeSize(): number {
    if (this.cachedSubtreeSize !== undefined)
      return this.cachedSubtreeSize;
    this.cachedSubtreeSize = 1;
    for (const task of this.children)
      this.cachedSubtreeSize += task.subtreeSize;
    return this.cachedSubtreeSize;
  }
}

type Tasks = { [id: number]: Task };

async function loadTasks(engine: EngineProxy): Promise<Tasks> {
  const result: Tasks = {};

  const it = engine.query(`
  SELECT import('chrome.chrome_tasks');

  SELECT
    task_id as id,
    task_name as name,
    ts,
    dur,
    parent_task_id as parentTaskId
  FROM chrome_tasks
  `).iter({
    id: NUM,
    name: STR,
    parentTaskId: NUM_NULL,
    ts: NUM,
    dur: NUM,
  });

  for (; it.valid(); it.next()) {
    result[it.id] = new Task(
      it.id,
      it.name,
      it.ts,
      it.dur,
      it.parentTaskId ?? undefined);
  }

  for (const task of Object.values(result)) {
    if (task.parentTaskId !== undefined) {
      const parentTask = result[task.parentTaskId];
      task.parentTask = parentTask;
      parentTask.children.push(task);
    }
  }

  return result;
}

class TaskNode implements m.ClassComponent<TaskNodeAttrs> {
  requestedData: boolean = false;
  children?: TaskNodeAttrs[];
  id: number;
  engine: EngineProxy;
  tasks: Tasks;

  constructor(vnode: m.Vnode<TaskNodeAttrs>) {
    this.engine = vnode.attrs.engine;
    this.id = vnode.attrs.id;
    this.tasks = vnode.attrs.tasks;
  }

  view(vnode: m.Vnode<TaskNodeAttrs, this>): m.Children {
    const task = vnode.attrs.tasks[vnode.attrs.id];
    return m(TreeNode, {
      left: task.name,
      right: `Subtree: ${task.subtreeSize}`,
      collapsed: true,
      onCollapseChanged: () => {
        this.loadChildrenIfNeeded(task);
      },
    },
      ...((this.children || [])).map((attrs) => m(TaskNode, attrs)));
  }

  loadChildrenIfNeeded(task: Task) {
    if (this.children !== undefined) return;

    this.children = task.children.map((child) => ({
      id: child.id,
      tasks: this.tasks,
      engine: this.engine,
    }));
  }
}

export class ChromeTasksTreeTab extends BottomTab {
  static readonly kind = 'org.perfetto.ChromeTasksTreeTab';
  tasks?: Tasks;

  static create(args: NewBottomTabArgs): ChromeTasksTreeTab {
    return new ChromeTasksTreeTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.load();
  }

  private async load() {
    this.tasks = await loadTasks(this.engine);
    globals.rafScheduler.scheduleFullRedraw();
  }

  renderTabCanvas() { }

  viewTab(): void | m.Children {
    if (!this.tasks) return null;
    const rootTasks: m.Child[] = [];
    for (const task of Object.values(this.tasks)) {
      if (task.parentTask !== undefined) continue;
      rootTasks.push(m(TaskNode, {
        engine: this.engine,
        tasks: this.tasks,
        id: task.id,
      }));
    }
    return m('div.details-panel', m(Tree, rootTasks));
  }

  getTitle(): string {
    return 'Chrome tasks';
  }

  isLoading() {
    return this.tasks === undefined;
  }
}

bottomTabRegistry.register(ChromeTasksTreeTab);