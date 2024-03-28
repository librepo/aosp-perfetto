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
}

/**
 * A tiny state machine that ensures async tasks are not executed concurrently.
 *
 * If a task is run while a previous one is still running, it is enqueued and
 * run after the first task completes.
 *
 * If multiple tasks are enqueued, only the most recent task is run.
 */
export class AsyncLimiter {
  private running = false;
  private queued?: Task;

  run(cb: Callback): Promise<void> {
    if (!this.running) {
      return this.runCallback(cb);
    } else {
      if (this.queued) {
        this.queued.deferred.resolve();
      }
      const task = {cb, deferred: defer<void>()};
      this.queued = task;
      return task.deferred;
    }
  }

  private async runCallback(cb: Callback): Promise<void> {
    this.running = true;
    await cb();
    this.running = false;

    const queued = this.queued;
    if (queued) {
      this.queued = undefined;
      this.runQueued(queued);
    }
  }

  private async runQueued(task: Task): Promise<void> {
    await this.runCallback(task.cb);
    task.deferred.resolve();
  }
}
