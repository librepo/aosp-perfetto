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

import {lookupPath, Path, setPath} from '../base/object_utils';

export type Migrate<T> = (init: unknown) => T;

// Describes a generic edit on a store of type T.
export type Edit<T> = (draft: Draft<T>) => void;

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
}

// Factory method to create a new store, which lets the underlying store
// implementation change arbitrarily.
export function createStore<T>(initialState: T) {
  return new StoreImpl<T>(initialState);
}

// Root store implementation.
class StoreImpl<T> implements Store<T> {
  private _state: T;

  constructor(initialState: T) {
    this._state = initialState;
    // TODO maybe freeze state
  }

  get state() {
    return this._state;
  }

  edit(edit: Edit<T>|Edit<T>[]): void {
    if (Array.isArray(edit)) {
      return this.applyEdits(edit);
    } else {
      return this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<T>[]): void {
    const oldState = this._state;
    let newState = oldState;

    edits.forEach((edit) => {
      newState = produce(newState, edit);
    });

    this._state = newState;
  }
}

// A proxy store implementation.
// All edits are modified to operate on the subtree and passed back to the root
// store.
// With this proxy store, the type of the object at the path must be correct.
export class ProxyStore<T, RootT> implements Store<T> {
  constructor(
      private rootStore: Store<RootT>,
      private path: Path,
  ) {}

  get state(): T {
    return lookupPath<T>(this.rootStore.state, this.path);
  }

  edit(edit: Edit<T>|Edit<T>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<T>[]): void {
    // Transform edits to work on the root store.
    const rootEdits = edits.map(
        (edit) => (state: Draft<RootT>) => {
          // Extract subtree and apply edits to it.
          const subtree = lookupPath<Draft<T>>(state, this.path);
          edit(subtree);
        },
    );

    // Apply edits to the root store.
    this.rootStore.edit(rootEdits);
  }
}

// This proxy store implementation works best when the subtree we're basing it
// on in the root store has an unknown type.
// E.g.
// ```
// const store = createStore({
//   foo: unknown|any;
// });
//
// interface SubType { ... some concrete interface ... };
//
// const proxy = new CachedProxyStore<SubType>(store, ['foo'], (init) => ...);
// ```
// All accesses to the underlying store are channelled through a migrate
// function, whose job it is to convert the subtree in the root store to
// something that fits our proxy store's type. For performance, the state
// returned from the migrate function is cached and only updated when we detect
// the subtree in the root has been modified.
// An nice feature of this proxy is that creating it does not modify the root
// store at all. We only modify the root store when edit() is called, thus
// avoiding potentially surprising modifications.
//
// The migration function must take an unknown type (the state in the root
// store) and return a value that matches the type of this proxy store.
// This migration should be done however you see fit for your data type.
// E.g.
// - Version number
// - Use a validation library.
// Avoid type assertions unless you're very sure the underlying type is what
// you think it is.
export class CachedProxyStore<T, RootT> implements Store<T> {
  private cachedStore: Store<T>;
  private previousState: unknown;

  constructor(
      private readonly rootStore: Store<RootT>,
      private readonly path: Path,
      private readonly migrate: (init: unknown) => T,
  ) {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    this.previousState = rootState;
    this.cachedStore = createStore(this.migrate(rootState));
  }

  get state(): T {
    return this.getLocalStore().state;
  }

  edit(edit: Edit<T>|Edit<T>[]): void {
    const store = this.getLocalStore();

    // Apply the edit to our local store
    store.edit(edit);

    // Apply edits to our root store
    this.rootStore.edit((draft) => {
      setPath(draft, this.path, store.state);
    });
  }

  private getLocalStore(): Store<T> {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    if (this.previousState === rootState) {
      // Underlying state has not changed, return the cached store.
      return this.cachedStore;
    } else {
      // Underlying state has changed, migrate it and create a new store,
      // caching it in the process.
      this.previousState = rootState;
      return this.cachedStore = createStore(this.migrate(rootState));
    }
  }
}
