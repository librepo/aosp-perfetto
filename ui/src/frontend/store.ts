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

import {NotSupportedError} from './keyboard_layout_map';

export type Action<T> = (draft: Draft<T>) => void|Draft<T>;

export type Unsubscribe = () => void;
export type SubscriptionCallback<T> =
    (state: T, oldState: T, patches: Patch[]) => void;

enablePatches();

export interface Store<StateT> {
  // Get access to the store's state.
  // This returned object is frozen, effectively immutable.
  get state(): StateT;
  // Apply one or more actions on the store's state.
  dispatch(...action: Action<StateT>[]): Patch[];
  // Create a new proxy store on a sub-path of the state.
  // This path doesn't need to exist (yet).
  // TODO(stevegolton): What happens when it doesn't exist, and you call
  // proxystore.dispatch() or proxystore.state on it?
  createProxy<SubStateT>(path: Path): Store<SubStateT>;
  // Get notified when actions are dispatched on this store.
  subscribe(callback: SubscriptionCallback<StateT>): Unsubscribe;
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

  dispatch(...actions: Action<StateT>[]) {
    const totalPatches: Patch[] = [];
    const oldState = this._state;
    // Apply all actions in one go
    // TODO(stevegolton): Is there an immer-native way of doing this?
    for (const action of actions) {
      this._state = produce(this._state, action, (patches, _) => {
        totalPatches.push(...patches);
      });
    }
    this.subscriptions.forEach((sub) => {
      sub(this._state, oldState, totalPatches);
    });
    return totalPatches;
  }

  createProxy<SubStateT>(path: Path): Store<SubStateT> {
    // Update the state at the path with this new initial state
    return new StoreProxyImpl<StateT, SubStateT>(this, path);
  }

  subscribe(callback: SubscriptionCallback<StateT>): Unsubscribe {
    this.subscriptions.add(callback);
    return () => {
      this.subscriptions.delete(callback);
    };
  }
}

// A store proxy exposes a certain subtree of a store.
// All actions are passed back to the store.
// You can create proxies from proxies.
export class StoreProxyImpl<ParentStateT, StateT> implements Store<StateT> {
  constructor(
      private parentStore: Store<ParentStateT>,
      private rootPath: Path,
  ) {}

  get state(): StateT {
    return lookupPath(this.parentStore.state, this.rootPath);
  }

  dispatch(action: Action<StateT>) {
    return this.parentStore.dispatch((state: Draft<ParentStateT>) => {
      const draftSubtree: Draft<StateT> = lookupPath(state, this.rootPath);
      // TODO avoid using "any" here
      const newSubtree = action(draftSubtree);
      if (newSubtree) {
        let o: any = state;
        for (const key of this.rootPath.slice(0, -1)) {
          if (key in o) {
            o = o[key];
          } else {
            throw new Error(`Object doesn\'t include key ${key}`);
          }
        }
        const finalKey = this.rootPath[this.rootPath.length - 1];
        o[finalKey] = newSubtree;
        return undefined;
      } else {
        return undefined;
      }
    });
  }

  createProxy<NewSubStateT>(path: Path): Store<NewSubStateT> {
    // Update the state at the path with this new initial state
    const fullPath = [...this.rootPath, ...path];
    return new StoreProxyImpl<ParentStateT, NewSubStateT>(
        this.parentStore, fullPath);
  }

  subscribe(_callback: SubscriptionCallback<StateT>): Unsubscribe {
    throw new NotSupportedError('ProxyStore subscriptions not implemented yet');
  }
}
