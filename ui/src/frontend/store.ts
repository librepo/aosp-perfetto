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

/*
This module provides an implementation of an immutable data store.

An immutable data store is a plain old javascript object, but the entire object
is immutable. This means that the object may not be modified directly like so:

```ts
datastore.foo = 123;
datastore.list.push('foo');
```

All modifications must instead go through the edit() function of the store.

```ts
store.edit((draft) => {
  draft.foo = 123;
});
store.edit((draft) => {
  draft.list.push('foo);
});
```

An immutable data store has multiple benefits over a simple mutable object.

Guaranteed Mutability
If you take a reference to the store or a subtree of the store, then this
object is guaranteed to remain the un-changed. If the data was mutable, we
would have to take a deep (expensive) copy of the data to achieve the same
guarantees.

Change Detection
Change detection is simple, one can simply compare the object references of
the store against a previous version to detect if anything in that subtree
changed.

Lightweight Snapshots
If we take a copy of the store, this is a very lightweight. This enables us to
be able to take a snapshot of the store at any moment which enables simple
undo history.

Usage:
```ts
// Create a new store passing some initial state
const store = createStore({foo: {bar: 'baz'}});

// Edit the store
store.edit((draft) => {
  draft.foo.bar = 'quz';
});

// Subscribe for changes on the store
const unsub = store.subscribe(() => console.log('Store updated!'));

// Unsubscribe
unsub.dispose();

// Create a sub-store
const substore = store.createSubstore(['foo'], (raw) => raw as {bar: string});

// Substores support the same interface as root stores.
*/

export type Migrate<T> = (init: unknown) => T;
export type Edit<T> = (draft: Draft<T>) => void;
export type Callback<T> = (store: Store<T>, previous: T) => void;

// Describes a generic interface to all stores.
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
  // specific subtree of its parent store.
  //
  // |path| describes the location of the subtree described using an array of
  // string|number values.
  // E.g.
  // Given a store whose state takes the form:
  // {
  //   foo: {
  //     bar: [ {baz: 123}, {baz: 42} ],
  //   },
  // }
  //
  // The a substore crated on path: ['foo','bar', 1] would only see the tree:
  // {
  //   baz: 42,
  // }
  //
  // All reads and edits made to the sub store are written through to the parent
  // store.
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
  createSubStore<U>(path: Path, migrate: Migrate<U>): Store<U>;

  // Register to be notified when edits are made to the store.
  subscribe(callback: Callback<T>): Disposable;
}

// Create a new store.
export function createStore<T>(initialState: T) {
  return new RootStore<T>(initialState);
}

// Implementation of a "root" store.
class RootStore<T> implements Store<T> {
  private internalState: T;
  private subscriptions = new Set<Callback<T>>();

  constructor(initialState: T) {
    // Run initial state through immer to take advantage of auto-freezing
    this.internalState = produce(initialState, () => {});
  }

  get state() {
    return this.internalState;
  }

  edit(edit: Edit<T>|Edit<T>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<T>[]): void {
    const originalState = this.internalState;

    const newState = edits.reduce((state, edit) => {
      return produce(state, edit);
    }, originalState);

    if (originalState !== newState) {
      this.internalState = newState;

      // Notify subscribers
      this.subscriptions.forEach((sub) => {
        sub(this, originalState);
      });
    }
  }

  createSubStore<U>(path: Path, migrate: Migrate<U>): Store<U> {
    return new SubStore(this, path, migrate);
  }

  subscribe(callback: Callback<T>): Disposable {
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

// Implementation of a sub-store, a store which is based on the subtree of
// another store.
class SubStore<T, ParentT> implements Store<T> {
  private parentState: unknown;
  private cachedState: T;
  private parentStoreSubscription: Disposable;
  private subscriptions = new Set<Callback<T>>();

  constructor(
      private readonly parentStore: Store<ParentT>,
      private readonly path: Path,
      private readonly migrate: (init: unknown) => T,
  ) {
    this.parentState = this.lookupPath();

    // Run initial state through immer to take advantage of auto-freezing
    this.cachedState = produce(migrate(this.parentState), () => {});

    // Subscribe to parent store changes.
    this.parentStoreSubscription = this.parentStore.subscribe(() => {
      const newRootState = this.lookupPath();
      // If the new root state isn't what we expected, notify our subscribers,
      // avoids notifying subscribers twice when we edit this store.
      // Defer the actual migration to the state getter.
      if (newRootState !== this.parentState) {
        this.subscriptions.forEach((callback) => {
          callback(this, this.cachedState);
        });
      }
    });
  }

  private lookupPath(): unknown {
    // Look up path from parent store, but just return undefined if the path
    // doesn't exist.
    try {
      return lookupPath<unknown>(this.parentStore.state, this.path);
    } catch (error) {
      if (error instanceof TypeError) {
        console.warn('Failed to fetch state from parent store at ', this.path);
        return undefined;
      } else {
        throw error;
      }
    }
  }

  get state(): T {
    // Check if underlying state has changed in parent store.
    const parentState = this.lookupPath();
    if (this.parentState === parentState) {
      // Underlying state has not changed, return the cached state.
      return this.cachedState;
    } else {
      // Underlying state has changed, migrate it.
      this.parentState = parentState;

      // Run modifications through immer to take advantage of auto-freezing
      return this.cachedState = produce(this.cachedState, () => {
               return this.migrate(parentState);
             });
    }
  }

  edit(edit: Edit<T>|Edit<T>[]): void {
    if (Array.isArray(edit)) {
      this.applyEdits(edit);
    } else {
      this.applyEdits([edit]);
    }
  }

  private applyEdits(edits: Edit<T>[]): void {
    const originalState = this.cachedState;

    const newState = edits.reduce((state, edit) => {
      return produce(state, edit);
    }, originalState);

    if (originalState !== newState) {
      // Setting our previous parent store state before writing to our parent
      // store means that we will think that no changes are made in our
      // subscription callback.
      this.parentState = newState;
      try {
        // Apply edits to our root store
        this.parentStore.edit((draft) => {
          setPath(draft, this.path, newState);
        });
      } catch (error) {
        if (error instanceof TypeError) {
          console.warn('Failed to update root store at ', this.path);
        } else {
          throw error;
        }
      }

      this.cachedState = newState;

      // Notify subscribers
      this.subscriptions.forEach((sub) => {
        sub(this, originalState);
      });
    }
  }

  createSubStore<SubtreeState>(path: Path, migrate: Migrate<SubtreeState>):
      Store<SubtreeState> {
    const fullPath = [...this.path, ...path];
    return new SubStore(this.parentStore, fullPath, migrate);
  }

  subscribe(callback: Callback<T>): Disposable {
    this.subscriptions.add(callback);
    return {
      dispose: () => {
        this.subscriptions.delete(callback);
      },
    };
  }

  dispose(): void {
    this.parentStoreSubscription.dispose();
  }
}
