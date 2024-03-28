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

import {Deferred, defer} from './deferred';

type Callback = () => Promise<void>;

interface Task {
  deferred: Deferred<void>;
  cb: Callback;
  next?: Task;
}

/**
 * A tiny task queue management utility that ensures async tasks are not
 * executed concurrently.
 *
 * If a task is run while a previous one is still running, it is enqueued and
 * run after the first task completes.
 *
 * If multiple tasks are enqueued, only the latest task is run.
 */
export class AsyncLimiter {
  // Pointer to the most recently added task in the queue
  private taskQueue?: Task;

  /**
   * Run or schedule a task to be run.
   *
   * @param cb The task.
   * @returns A promise that resolves when either the task has finished
   * executing, or after the task has silently been discarded because a newer
   * task was enqueued.
   */
  run(cb: Callback): Promise<void> {
    const deferred = defer<void>();
    const task = {cb, deferred};

    if (this.taskQueue) {
      // There's already a task running so enqueue this task to run next
      this.taskQueue.next = task;
      this.taskQueue = task;
    } else {
      // No tasks running, star the task queue immediately
      this.taskQueue = task;
      runTask(task, () => {
        this.taskQueue = undefined;
      });
    }

    return deferred;
  }
}

/**
 * Runs the given task and any following tasks.
 *
 * @param task The task to run.
 * @param onComplete Called once the queue of tasks has been completed.
 */
function runTask(task: Task, onComplete: () => void): void {
  // Find the final task in the queue, quietly resolving intermediate tasks
  while (task.next) {
    task.deferred.resolve();
    task = task.next;
  }

  task
    .cb()
    .then(() => {
      task.deferred.resolve();
    })
    .catch((e) => {
      task.deferred.reject(e);
    })
    .finally(() => {
      // By this point we might have had some more tasks added to the queue, so
      // try running the next task
      if (task.next) {
        runTask(task.next, onComplete);
      } else {
        onComplete();
      }
    });
}
