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
import {lookupPath, Path, setPath} from '../base/object_utils';

export type Migrate<T> = (init: unknown) => T;

// Describes a generic edit on a store of type T.
export type Edit<T> = (draft: Draft<T>) => void;

// Describes a callback from a store notifying subscribers of state changes.
export type SubscriptionCallback<T> = (state: T, oldState: T) => void;

// Describes a generic store of type T where T is the type of the state object
// the store manages.
// A store can be edited, subscribed to, and have proxies created from it.
export interface Store<T> {
  // Access to the store's state.
  // This state should be treated as immutable. It may be frozen in the future.
  get state(): T;

  // Apply one or multiple edits. Multiple edits are applied atomically.
  // If any edits throw, the state is left unchanged.
  // Subscribers are only called after all edits are made.
  // Note: Purposely avoided using ...rest parameters here to avoid overflowing
  // the stack when passing huge arrays of edits.
  edit(edits: Edit<T>|Edit<T>[]): void;

  // Create a new proxy store on a sub-tree of the state.
  // This proxy store looks and feels like a regular store, but acts only on a
  // specific subtree within its root store.
  //
  // The path doesn't need to exist in the object, but operations will be
  // limited until it does.
  // When the path is missing:
  //  - Accessing state on the proxy will throw.
  //  - Calling edit() on the proxy will throw.
  //  - The proxy won't notify subscribers the first time the subtree becomes
  //    defined, or when it becomes undefined.
  createProxy<ProxyT>(path: Path, migrate: Migrate<ProxyT>): Store<ProxyT>;

  // Register to be notified when edits are made to the store.
  // The callback will be called whenever edits are made to the state managed by
  // this store.
  // Callbacks are passed the old state (state of the store before applying the
  // edit(s)) and the new (current) state.
  subscribe(callback: SubscriptionCallback<T>): Disposable;
}

// Factory method to create a new store, which lets the underlying store
// implementation change arbitrarily.
export function createStore<T>(initialState: T) {
  return new StoreImpl<T>(initialState);
}

// Root store implementation.
class StoreImpl<State> implements Store<State> {
  private _state: State;
  private subscriptions = new Set<SubscriptionCallback<State>>();

  constructor(initialState: State) {
    this._state = initialState;
  }

  get state() {
    return this._state;
  }

  // Back-door to set state without using immer or notifying subscribers
  set state(state: State) {
    this._state = state;
  }

  edit(edit: Edit<State>|Edit<State>[]): void {
    if (Array.isArray(edit)) {
      return this.applyEdits(edit);
    } else {
      return this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<State>[]): void {
    const oldState = this._state;
    let newState = oldState;

    edits.forEach((edit) => {
      newState = produce(newState, edit);
    });

    // Notify subscribers only if the state has changed.
    if (oldState !== newState) {
      this.subscriptions.forEach((sub) => {
        sub(newState, oldState);
      });

      // It's important this is done last in order to keep updates atomic.
      this._state = newState;
    }
  }

  createProxy<ProxyState>(path: Path, migrate: Migrate<ProxyState>):
      Store<ProxyState> {
    return new ProxyStoreImpl(this, path, migrate);
  }

  subscribe(callback: SubscriptionCallback<State>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }
}

// This proxy store implementation works even when the subtree we're basing it
// on in the root store has an unknown type.
// E.g.
// ```
// interface RootState {dict: {[key: string]: unknown}};
// interface ProxyState {foo: string};
//
// const store = createStore({dict: {}});
// const migrate = (init: unknown) => (init ?? {foo: 'bar'}) as ProxyState;
// const proxyStore = new ProxyStoreImpl(store, ['foo'], migrate);
// ```
//
// All accesses to the underlying store are channelled through a migrate
// function, whose job it is to convert the subtree in the root store to
// something that fits our proxy store's type. For performance, the state
// returned from the migrate function is cached and only updated when we detect
// the subtree in the root has been modified.
//
// An nice feature of this proxy is that creating it does not modify the root
// store at all. We only modify the root store when edit() is called, thus
// avoiding potentially surprising modifications and vastly improving
// performance.
//
// The migrate function must take an unknown type (the state in the root store)
// and return a value that matches the type of this proxy store.
// This migration should be done however you see fit for your data type.
// E.g.
// - Version number.
// - Validation library.
// Avoid type assertions unless you're absolutely sure the underlying type is
// what you think it is!
class ProxyStoreImpl<State, RootState> implements Store<State> {
  private cachedStore: StoreImpl<State>;
  private previousState: unknown;

  constructor(
      private readonly rootStore: Store<RootState>,
      private readonly path: Path,
      private readonly migrate: (init: unknown) => State,
  ) {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    this.previousState = rootState;
    this.cachedStore = new StoreImpl(this.migrate(rootState));
  }

  get state(): State {
    return this.localStore.state;
  }

  edit(edit: Edit<State>|Edit<State>[]): void {
    const store = this.localStore;

    // Apply the edit to our local store
    store.edit(edit);

    // Apply edits to our root store
    this.rootStore.edit((draft) => {
      setPath(draft, this.path, store.state);
    });
  }

  private get localStore(): Store<State> {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    if (this.previousState === rootState) {
      // Underlying state has not changed, return the cached store.
      return this.cachedStore;
    } else {
      // Underlying state has changed, migrate it and create a new store,
      // caching it in the process.
      this.previousState = rootState;
      this.cachedStore.state = this.migrate(rootState);
      return this.cachedStore;
    }
  }

  createProxy<ProxyState>(path: Path, migrate: Migrate<ProxyState>):
      Store<ProxyState> {
    const fullPath = [...this.path, ...path];
    return new ProxyStoreImpl(this.rootStore, fullPath, migrate);
  }

  // Note: Subscribers will not be notified when a modification is made to our
  // subtree from the root store. This is a limitation of this proxy store
  // implementation at the moment, however no one is using this feature.
  // TODO(stevegolton): Fix this.
  subscribe(callback: SubscriptionCallback<State>): Disposable {
    return this.cachedStore.subscribe(callback);
  }
}
