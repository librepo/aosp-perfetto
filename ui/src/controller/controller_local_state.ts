import {globals} from './globals';

// Copyright (C) 2018 The Android Open Source Project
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


// Used to keep track of state across all track controllers.

export class ControllerLocalState {
  private static _instance: ControllerLocalState;
  private pendingQueries = 0;

  static get Instance() {
    return this._instance || (this._instance = new this());
  }

  addPending(numberToAdd: number) {
    const previous = this.isPending();
    this.pendingQueries += numberToAdd;

    if (this.isPending() !== previous) {
      globals.publish('Pending', this.isPending());
    }
  }

  private isPending() {
    return this.pendingQueries > 0;
  }
}