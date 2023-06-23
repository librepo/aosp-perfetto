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

import produce, {Draft} from 'immer';

import {Disposable} from '../base/disposable';
import {lookupPath, Path} from '../base/object_utils';

import {exists} from './widgets/utils';

export class StoreError extends Error {
  constructor(message: string) {
    super(message);
    this.name = 'StoreError';
  }
}

export type Action<T> = (draft: Draft<T>) => void|Draft<T>;

export type SubscriptionCallback<T> = (state: T, oldState: T) => void;

export interface Store<T> extends Disposable {
  // Get access to the store's state.
  // This returned object is frozen, effectively immutable.
  get state(): T;

  // Apply one or multiple edits. Multiple editsa are applied atomically.
  // If any edits throw, the state is left alone.
  // Subscribers are only called after the entire block of modifications are
  // made.
  // Note: We purposely avoid using rest parameters here to avoid overflowing
  // the stack when passing large numbers of edits.
  edit(edits: Action<T>|Action<T>[]): void;

  // Create a new proxy store on a sub-path of the state.
  // The path doesn't need to exist in the object, but operations will be
  // limited until the path does exist.
  //  - Accessing state on the proxystore will throw.
  //  - Calling edit() on the proxy store will throw.
  //  - No subscribers will be notified of changes.
  // One caveat to note is the proxy won't notify subscribers the first time
  // the subtree comes into existence, or when it becomes undefined.
  // The creator of the proxy store should really make sure the subtree exists
  // so the case where it doesn't is treated as 'best effort'.
  createProxy<SubStateT>(path: Path): Store<SubStateT>;

  // Register for notifications when edits are made to the store.
  // The callback will be called whenever edits are made to any path inside this
  // store, or this subtree.
  subscribe(callback: SubscriptionCallback<T>): Disposable;
}

// Factory method to create a new store.
// Lets the underlying store implementation change arbitrarily.
export function createStore<T>(initialState: T) {
  return new StoreImpl<T>(initialState);
}

class StoreImpl<T> implements Store<T> {
  private _state: T;
  private subscriptions = new Set<SubscriptionCallback<T>>();

  constructor(initialState: T) {
    this._state = initialState;
  }

  dispose() {
    // No-op
  }

  get state() {
    return this._state;
  }

  edit(edit: Action<T>|Action<T>[]): void {
    if (Array.isArray(edit)) {
      return this.applyEdits(edit);
    } else {
      return this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Action<T>[]): void {
    const oldState = this._state;
    let newState = oldState;

    // Apply the edits, generating a flat list of patches
    edits.forEach((edit) => {
      newState = produce(newState, edit);
    });

    // Notify subscribers only if the state has changed
    if (oldState !== newState) {
      this.subscriptions.forEach((sub) => {
        sub(newState, oldState);
      });
    }

    // Finally, apply the state
    this._state = newState;
  }

  createProxy<ProxyT>(path: Path): Store<ProxyT> {
    return new StoreProxyImpl<T, ProxyT>(this, path);
  }

  subscribe(callback: SubscriptionCallback<T>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }
}

// A store proxy exposes a certain subtree of a store.
// All edits are passed back to the root store.
// You can create proxies from proxies.
export class StoreProxyImpl<RootT, T> implements Store<T> {
  private subscriptions = new Set<SubscriptionCallback<T>>();
  private rootSubscription;

  constructor(
      private rootStore: Store<RootT>,
      private path: Path,
  ) {
    this.rootSubscription = rootStore.subscribe(this.rootUpdateHandler);
  }

  dispose() {
    this.rootSubscription.dispose();
  }

  private rootUpdateHandler = (newState: RootT, oldState: RootT) => {
    const newSubState = lookupPath<T, RootT>(newState, this.path);
    const oldSubState = lookupPath<T, RootT>(oldState, this.path);
    if (exists(newSubState) && exists(oldSubState) &&
        newSubState != oldSubState) {
      this.subscriptions.forEach((subscription) => {
        subscription(newSubState, oldSubState);
      });
    }
  };

  get state(): T {
    const state = lookupPath<T, RootT>(this.rootStore.state, this.path);
    if (state === undefined) {
      throw new StoreError(`No such subtree ${this.path}`);
    }
    return state;
  }

  edit(edit: Action<T>|Action<T>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Action<T>[]): void {
    // Create a new list of edits applicable to the root store
    const rootEdits = edits.map((edit) => (state: Draft<RootT>) => {
      const subtree = lookupPath<Draft<T>, Draft<RootT>>(state, this.path);
      if (subtree === undefined) {
        throw new StoreError(`No such subtree ${this.path}`);
      }
      const newSubtree = edit(subtree);

      // If the edit returned a new state object, insert it into the parent
      if (newSubtree) {
        let o: any = state;
        for (const key of this.path.slice(0, -1)) {
          if (key in o) {
            o = o[key];
          } else {
            throw new Error(`Path doesn't exist: ${this.path}`);
          }
        }
        const finalKey = this.path[this.path.length - 1];
        o[finalKey] = newSubtree;
      }
    });

    // Apply the edits to the root store
    this.rootStore.edit(rootEdits);
  }

  createProxy<NewSubStateT>(path: Path): Store<NewSubStateT> {
    const fullPath = [...this.path, ...path];
    return new StoreProxyImpl<RootT, NewSubStateT>(this.rootStore, fullPath);
  }

  subscribe(callback: SubscriptionCallback<T>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }
}
