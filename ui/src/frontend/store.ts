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

import produce, {Draft, enablePatches, Patch} from 'immer';

import {lookupPath, Path} from '../base/object_utils';

export type Action<T> = (draft: Draft<T>) => void|Draft<T>;

// We can use Symbol.dispose when it lands in Typescript 5.2
export const dispose = Symbol('dispose');

interface IDisposable {
  [dispose]: () => void,
}

export type Unsubscribe = () => void;
export type SubscriptionCallback<T> =
    (state: T, oldState: T, patches: Patch[]) => void;

enablePatches();

export interface Store<StateT> {
  // Get access to the store's state.
  // This returned object is frozen, effectively immutable.
  get state(): StateT;

  // Apply one or multiple edits.
  // Note: We purposely avoid using rest parameters here as the number of edits
  // could potentially be very large, which can cause a stack overflow.
  edit(actions: Action<StateT>|Action<StateT>[]): Patch[];

  // Create a new proxy store on a sub-path of the state.
  // This path doesn't need to exist (yet).
  // TODO(stevegolton): What happens when it doesn't exist, and you call
  // proxystore.edit() or proxystore.state on it?
  createProxy<SubStateT>(path: Path): Store<SubStateT>;

  // Register for notifications when edits are made to the store.
  subscribe(callback: SubscriptionCallback<StateT>): IDisposable;
}

// Factory method to create a new store.
// Lets the underlying store implementation change arbitrarily.
export function createStore<StateT>(initialState: StateT) {
  return new StoreImpl<StateT>(initialState);
}

// TODO
// - Multiple patches at once + squashed patches when calling subscribers
// - Passing functions for matching patches - for AND'ing and OR'ing paths
class StoreImpl<StateT> implements Store<StateT> {
  private _state: StateT;
  private subscriptions = new Set<SubscriptionCallback<StateT>>();

  constructor(initialState: StateT) {
    this._state = initialState;
  }

  get state() {
    return this._state;
  }

  edit(edit: Action<StateT>|Action<StateT>[]): Patch[] {
    // Normalize input and pass to internal applyEdits() method
    if (Array.isArray(edit)) {
      return this.applyEdits(edit);
    } else {
      return this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Action<StateT>[]): Patch[] {
    const oldState = this._state;
    let newState = oldState;

    // Apply the edits, generating a flat list of patches
    const patches = edits.flatMap((edit) => {
      let totalPatches: Patch[] = [];
      newState = produce(newState, edit, (patches, _) => {
        totalPatches = patches;
      });
      return totalPatches;
    });

    // Update the state
    this._state = newState;

    // Notify subscribers
    this.subscriptions.forEach((sub) => {
      sub(this._state, oldState, patches);
    });

    return patches;
  }

  createProxy<SubStateT>(path: Path): Store<SubStateT> {
    // Update the state at the path with this new initial state
    return new StoreProxyImpl<StateT, SubStateT>(this, path);
  }

  subscribe(callback: SubscriptionCallback<StateT>): IDisposable {
    this.subscriptions.add(callback);
    return {
      [dispose]: () => {
        this.subscriptions.delete(callback);
      },
    };
  }
}

// A store proxy exposes a certain subtree of a store.
// All actions are passed back to the store.
// You can create proxies from proxies.
export class StoreProxyImpl<ParentStateT, StateT> implements Store<StateT> {
  private subscriptions = new Set<SubscriptionCallback<StateT>>();

  constructor(
      private parentStore: Store<ParentStateT>,
      private rootPath: Path,
  ) {}

  get state(): StateT {
    return lookupPath(this.parentStore.state, this.rootPath);
  }

  edit(edit: Action<StateT>|Action<StateT>[]): Patch[] {
    // Normalize input and pass to internal applyEdits() method
    if (Array.isArray(edit)) {
      return this.applyEdits(edit);
    } else {
      return this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Action<StateT>[]): Patch[] {
    // Pull out the subtree from the parent state
    const oldState = this.state;
    let newState = oldState;

    // Apply the edits, generating a flat list of patches
    const patches = edits.flatMap((edit) => {
      let totalPatches: Patch[] = [];
      newState = produce(newState, edit, (patches, _) => {
        totalPatches = patches;
      });
      return totalPatches;
    });

    // Apply the change to our parent
    this.parentStore.edit((draft) => {
      let o: any = draft;
      for (const key of this.rootPath.slice(0, -1)) {
        if (key in o) {
          o = o[key];
        } else {
          throw new Error(`Object doesn\'t include key ${key}`);
        }
      }
      const finalKey = this.rootPath[this.rootPath.length - 1];
      o[finalKey] = newState;
    });

    // Notify subscribers
    this.subscriptions.forEach((sub) => {
      sub(newState, oldState, patches);
    });
    return patches;
  }

  createProxy<NewSubStateT>(path: Path): Store<NewSubStateT> {
    const fullPath = [...this.rootPath, ...path];
    return new StoreProxyImpl<ParentStateT, NewSubStateT>(
        this.parentStore, fullPath);
  }

  subscribe(callback: SubscriptionCallback<StateT>): IDisposable {
    this.subscriptions.add(callback);
    return {
      [dispose]: () => {
        this.subscriptions.delete(callback);
      },
    };
  }
}
