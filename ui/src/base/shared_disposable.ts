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

import {AsyncDisposable} from './disposable';
import {assertFalse} from './logging';

/**
 * Adds reference counting to an AsyncDisposable.
 *
 * Allows you to share a disposable amongst multiple different entities which
 * may have differing lifecycles, and only have the resource cleared up once all
 * components have called dispose on it.
 *
 * @param resource The resource to manage.
 * @return Tuple containing the shared core, and the first disposable handle.
 *
 * @note This function is exposed to create AsyncShared objects rather than
 * exposing the implementation directly because this function creates the shared
 * but also creates and returns a new handle to it. THis is because it doesn't
 * make sense to have a shared without a handle, as the refcount would be 0 but
 * the underlying resource would not have been disposed, which is an invalid
 * state.
 *
 * @example
 * ```ts
 * // Create a shared disposable around an arbitrary disposable resource
 * const [shared, res] = makeSharedAsyncDisposable(resource);
 *
 * // Pass a the shared resource somewhere else (notice we don't await here,
 * // which detaches their lifecycle from ours - i.e. we don't know which task
 * // will finish first, us or them)
 * doStuff(shared);
 *
 * // Do something with the resource
 * await res.get().doStuff(...);
 *
 * // Dispose of our shared resource, the underlying resource will only be
 * // disposed once doStuff() is done with it too
 * await res.disposeAsync();
 *
 * // --cut--
 *
 * async function doStuff(shared) {
 *   const res = shared.take();
 *
 *   // Do stuff with the resource
 *   await res.get().doStuff(...);
 *
 *   // Dispose of the resource when we're done
 *   // Note: We should wrap this in a try-finally so errors don't stop the
 *   // cleanup from happening
 *   await res.disposeAsync();
 * }
 * ```
 *
 * This object will really come into it's own once we update to Typescript 5.2+
 * which introduces support for the 'using' keyword, which automatically calls
 * dispose on a disposable when it falls out of scope.
 *
 * @example
 * ```ts
 * {
 *   const [shared, res] = makeSharedAsyncDisposable(resource);
 *   await using res;
 *   doStuff(shared);
 *   await res.get().doStuff(...);
 *   // shared is automatically disposed here
 * }
 * ```
 */
export function makeAsyncShared<T extends AsyncDisposable>(
  resource: T,
): [AsyncShared<T>, AsyncSharedHandle<T>] {
  const shared = new AsyncSharedImpl<T>(resource);
  return [shared, shared.take()];
}

export interface AsyncShared<T extends AsyncDisposable> {
  /**
   * Has the underlying resource been disposed? If true, take() will throw.
   */
  readonly isDisposed: boolean;

  /**
   * Create a new shared handle, incrementing the reference count.
   *
   * Will throw if the underlying resource has already been disposed.
   */
  take(): AsyncSharedHandle<T>;
}

export interface AsyncSharedHandle<T extends AsyncDisposable>
  extends AsyncDisposable {
  /**
   * Has this handle been disposed?
   */
  readonly isDisposed: boolean;

  /**
   * Access the underlying resource.
   */
  get(): T;
}

class AsyncSharedImpl<T extends AsyncDisposable> implements AsyncShared<T> {
  // Count of the number of handles currently exposed
  private refCount = 0;

  // Record of whether this instance is disposed (not whether the underlying
  // instance is disposed)
  private _isDisposed = false;

  // This is our underlying disposable
  private readonly resource;

  constructor(resource: T) {
    this.resource = resource;
  }

  take(): AsyncSharedHandle<T> {
    // Take after dispose indicates invalid usage
    assertFalse(this._isDisposed);

    this.refCount++;
    return new AsyncSharedHandleImpl<T>(
      this.handleDispose.bind(this),
      this.resource,
    );
  }

  private async handleDispose() {
    assertFalse(this._isDisposed);

    if (--this.refCount === 0) {
      this._isDisposed = true;
      await this.resource.disposeAsync();
    }
  }

  get isDisposed(): boolean {
    return this._isDisposed;
  }
}

class AsyncSharedHandleImpl<T extends AsyncDisposable>
  implements AsyncSharedHandle<T>
{
  private readonly onDispose;
  private readonly resource;
  private _isDisposed = false;

  constructor(onDispose: () => Promise<void>, resource: T) {
    this.onDispose = onDispose;
    this.resource = resource;
  }

  get(): T {
    return this.resource;
  }

  async disposeAsync(): Promise<void> {
    // Disposing multiple times indicates invalid usage
    assertFalse(this.isDisposed);

    this._isDisposed = true;
    await this.onDispose();
  }

  get isDisposed(): boolean {
    return this._isDisposed;
  }
}
