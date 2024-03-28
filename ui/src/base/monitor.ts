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

import {assertUnreachable} from './logging';

type Reducer = () => unknown;
type Callback = () => Promise<void> | void;
enum State {
  Idle,
  Running,
}

/**
 * A little helper that:
 * - Monitors some immutable state and triggers a callback when it changes.
 * - Manages a state machine to ensure async callbacks don't run concurrently.
 */
export class Monitor {
  private oldState: unknown[];
  private state = State.Idle;
  private nextCallback?: Callback;
  constructor(private reducers: Reducer[]) {
    this.oldState = reducers.map(() => undefined);
  }

  poke(cb: Callback): void {
    const newState = this.reducers.map((f) => f());
    for (let i = 0; i < newState.length; ++i) {
      if (newState[i] !== this.oldState[i]) {
        this.update(cb);
        break;
      }
    }
    this.oldState = newState;
  }

  private update(cb: Callback): void {
    switch (this.state) {
      case State.Idle:
        Promise.resolve(cb()).then(() => {
          const nextCallback = this.nextCallback;
          if (nextCallback) {
            this.nextCallback = undefined;
            this.state = State.Idle;
            this.update(nextCallback);
          } else {
            this.state = State.Idle;
          }
        });
        this.state = State.Running;
        break;
      case State.Running:
        this.nextCallback = cb;
        break;
      default:
        assertUnreachable(this.state);
    }
  }
}
