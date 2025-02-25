// Copyright (C) 2020 The Android Open Source Project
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

import {clamp} from './math_utils';

interface Task {
  readonly startTimeMs: number;
  readonly message: string;
  progressPercent?: number;
}

interface TaskHandle extends Disposable {
  readonly updateProgress: (progressPercent: number) => void;
}

/**
 * This is a little class that keeps track of various tasks. A task is a little
 * chunk of work that users might want to see updates about. A task contains a
 * start time, and a progress value. It is deleted when the task is complete.
 *
 * Tasks can be registered in one of two ways depending on how you are running
 * your tasks.
 *
 * 1. Async If running your tasks using async/await, you should register tasks
 *    at the top of your async function and make sure to use using so that's
 *    disposed when the function completes.
 *
 * ```
 * async function foo() {
 *   using task = taskTracker.createTask('Doing foo...'); // Register the task.
 *   await loadFoo();
 *   task.updateProgress(50); // Optional: update progress.
 *   await loadBar();
 *   // The task is marked as complete once the function exits.
 * }
 * ```
 *
 * 2. If running your tasks using promise.then(), you can pass the promise to
 *    the task tracker instead, so that it can keep track of it
 *
 * ```
 * function foo() {
 *   // Create a classic promise chain using then/finally/etc.
 *   const promise = loadFoo().then(() => {
 *     return updateProgress(); // returns a promise
 *   }).then(() => {
 *     // ...
 *   });
 *   // Let the task tracker track the promise.
 *   taskTracker.trackPromise(promise, 'Doing foo...');
 *   // The task is marked as complete once the promise resolves.
 * }
 * ```
 */
export class TaskTracker {
  // Private internal list of pending tasks.
  private readonly _tasks = new Set<Task>();

  /**
   * Returns true if any tasks are currently pending, or false otherwise.
   */
  hasPendingTasks(): boolean {
    return this._tasks.size > 0;
  }

  /**
   * Returns the list of tasks that are currently pending, and their
   * corresponding statuses.
   */
  get tasks(): ReadonlySet<Readonly<Task>> {
    return this._tasks;
  }

  /**
   * If running your tasks using async/await, you should register tasks at the
   * top of your async function and make sure to use using so that's disposed
   * when the function completes.
   *
   * @param message - A human readable name/message for this task.
   * @returns - A disposable task handle which can be used to update the
   * progress and remove the task when it's complete.
   *
   * @example
   * ```
   * async function foo() {
   *   using task = taskTracker.createTask('Doing foo...'); // Register the task.
   *   await loadFoo();
   *   task.updateProgress(50); // Optional: update progress.
   *   await loadBar();
   *   // The task is marked as complete once the function exits.
   * }
   * ```
   */
  createTask(message: string): TaskHandle {
    const task: Task = {
      message,
      startTimeMs: new Date().getTime(),
    };

    this._tasks.add(task);
    console.log(`Task ${message}: Started`);

    return {
      [Symbol.dispose]: () => {
        this._tasks.delete(task);
        console.log(`Task ${message}: DONE`);
      },
      updateProgress: (progressPercent: number) => {
        task.progressPercent = clamp(progressPercent, 0, 100);
        console.log(`Task ${message}: ${progressPercent}%`);
      },
    };
  }

  /**
   * If running your tasks using promise.then().catch().finally(), you can pass
   * the promise to the task tracker so that the task is automatically removed
   * once the task is complete.
   *
   * @param promise - The promise to watch.
   * @param message - A human readable name/message for this task.
   *
   * @example
   * ```
   * function foo() {
   *   // Create a classic promise chain using then/finally/etc.
   *   const promise = loadFoo().then(() => {
   *     return updateProgress(); // returns a promise
   *   }).then(() => {
   *     // ...
   *   });
   *   // Let the task tracker track the promise.
   *   taskTracker.trackPromise(promise, 'Doing foo...');
   *   // The task is marked as complete once the promise resolves.
   * }
   * ```
   */
  trackPromise(promise: Promise<unknown>, message: string): void {
    const task: Task = {
      message,
      startTimeMs: new Date().getTime(),
    };

    this._tasks.add(task);
    console.log(`Task ${message}: Started`);

    promise.finally(() => {
      this._tasks.delete(task);
      console.log(`Task ${message}: DONE`);
    });
  }
}
