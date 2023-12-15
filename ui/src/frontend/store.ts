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
export type SubscriptionCallback<T> = (store: Store<T>) => void;

// Describes a generic store of type T where T is the type of the state object
// managed by the store.
// A store can be edited, subscribed to, and have subtree stores created from
// it.
//
// Note: stores should be disposed when they are no longer required, as they
// may make subscriptions to other stores which may prevent them from getting
// GC'd.
export interface Store<T> extends Disposable {
  // Access the store's state. Should be considered immutable, and it will be
  // frozen from if immer is configured to auto freeze.
  get state(): T;

  // Apply one or multiple edits. Multiple edits are applied atomically.
  // If any edits throw, the state is left unchanged.
  // Subscribers are only called after all edits are made.
  // Note: Purposely avoided using ...rest parameters here to avoid overflowing
  // the stack when passing huge arrays of edits.
  edit(edits: Edit<T>|Edit<T>[]): void;

  // Create a new store based on a sub-tree of this store's state.
  // This sub store looks and feels like a regular store, but acts only on a
  // specific subtree of its root store.
  //
  // |path| describes the location of the subtree described using an array of
  // string|number values.
  // E.g.
  // Given some state:
  // {
  //   foo: {
  //     bar: [
  //       {baz: 123},
  //       {baz: 42},
  //     ],
  //   },
  // }
  // The subtree at path: ['foo','bar', 1] evaluates to {baz: 42}
  //
  // |migrate| is called the first time we access our sub store's state and
  // whenever the subtree changes in the root store.
  // The migrate function takes the subtree state from our root store which has
  // unknown type and is responsible for returning a value whose type matches
  // that of the sub tree's state.
  //
  // Sub stores can be created over the top of paths which are not yet fully
  // defined.
  // E.g.
  // ```
  // interface RootState {dict: {[key: string]: unknown}};
  // interface SubState {foo: string};
  //
  // const store = createStore({dict: {}});
  // const migrate = (init: unknown) => (init ?? {foo: 'bar'}) as SubState;
  // const subStore = store.createSubStore(store, ['dict', 'foo'], migrate);
  // ```
  // In this example, |dict['foo']| will defined the first time we edit our
  // sub store. The sub store can also deal with the underlying value becoming
  // undefined again at some point in the future, and so is robust to
  // unpredictable changes to the root store.
  //
  // Note: migrate functions should properly validate the incoming state.
  // Blindly using type assertions can lead to instability.
  createSubStore<SubState>(path: Path, migrate: Migrate<SubState>):
      Store<SubState>;

  // Register to be notified when edits are made to the store.
  subscribe(callback: SubscriptionCallback<T>): Disposable;
}

// Create a new root store.
export function createStore<T>(initialState: T) {
  return new RootStore<T>(initialState);
}

class RootStore<State> implements Store<State> {
  private _state: State;
  private subscriptions = new Set<SubscriptionCallback<State>>();

  constructor(initialState: State) {
    // Run initial state through immer to take advantage of auto-freezing
    this._state = produce(initialState, () => {});
  }

  get state() {
    return this._state;
  }

  edit(edit: Edit<State>|Edit<State>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<State>[]): void {
    const oldState = this._state;

    const newState = edits.reduce((state, edit) => {
      return produce(state, edit);
    }, oldState);

    if (oldState !== newState) {
      this._state = newState;

      // Notify subscribers
      this.subscriptions.forEach((sub) => {
        sub(this);
      });
    }
  }

  createSubStore<SubtreeState>(path: Path, migrate: Migrate<SubtreeState>):
      Store<SubtreeState> {
    return new SubtreeStore(this, path, migrate);
  }

  subscribe(callback: SubscriptionCallback<State>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }

  dispose(): void {
    // No-op
  }
}

class SubtreeStore<SubtreeState, RootState> implements Store<SubtreeState> {
  private previousRootState: unknown;
  private _state: SubtreeState;
  private rootSub: Disposable;
  private subscriptions = new Set<SubscriptionCallback<SubtreeState>>();

  constructor(
      private readonly rootStore: Store<RootState>,
      private readonly path: Path,
      private readonly migrate: (init: unknown) => SubtreeState,
  ) {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    this.previousRootState = rootState;

    // Run initial state through immer to take advantage of auto-freezing
    this._state = produce(migrate(rootState), () => {});

    this.rootSub = this.rootStore.subscribe((rootStore) => {
      const newRootState = lookupPath<unknown>(rootStore.state, this.path);
      if (newRootState !== this.previousRootState) {
        // Notify subscribers
        this.subscriptions.forEach((sub) => {
          sub(this);
        });
      }
    });
  }

  get state(): SubtreeState {
    const rootState = lookupPath<unknown>(this.rootStore.state, this.path);
    if (this.previousRootState === rootState) {
      // Underlying state has not changed. Return the cached store.
      return this._state;
    } else {
      // Underlying state has changed. Migrate it.
      this.previousRootState = rootState;

      // Run initial state through immer to take advantage of auto-freezing
      const newState = produce(this.migrate(rootState), () => {});
      return this._state = newState;
    }
  }

  edit(edit: Edit<SubtreeState>|Edit<SubtreeState>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<SubtreeState>[]): void {
    const oldState = this._state;

    const newState = edits.reduce((state, edit) => {
      return produce(state, edit);
    }, oldState);

    if (oldState !== newState) {
      this.previousRootState = newState;
      try {
        // Apply edits to our root store
        this.rootStore.edit((draft) => {
          setPath(draft, this.path, newState);
        });
      } catch (error) {
        if (error instanceof TypeError) {
          console.warn('Failed to update root store at ', this.path);
        } else {
          throw error;
        }
      }

      // Notify subscribers
      this.subscriptions.forEach((sub) => {
        sub(this);
      });

      this._state = newState;
    }
  }

  createSubStore<SubtreeState>(path: Path, migrate: Migrate<SubtreeState>):
      Store<SubtreeState> {
    const fullPath = [...this.path, ...path];
    return new SubtreeStore(this.rootStore, fullPath, migrate);
  }

  subscribe(callback: SubscriptionCallback<SubtreeState>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }

  dispose(): void {
    this.rootSub.dispose();
  }
}
