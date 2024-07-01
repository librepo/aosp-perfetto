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

import {makeAsyncShared} from './shared_disposable';

const dummyResource = {
  disposeAsync: async () => {},
};

describe('AsyncShared', () => {
  it('allows access to the underlying disposable', async () => {
    const [_, handle] = makeAsyncShared(dummyResource);

    expect(handle.get()).toBe(dummyResource);
  });

  it('disposes when refcount drops to 0', async () => {
    const order: string[] = [];

    const disposable = {
      disposeAsync: async () => {
        order.push('dispose');
      },
    };

    order.push('create a');
    const [shared, a] = makeAsyncShared(disposable);

    order.push('clone b');
    const b = shared.take();

    order.push('dispose a');
    await a.disposeAsync();

    order.push('dispose b');
    await b.disposeAsync();

    expect(order).toEqual([
      'create a',
      'clone b',
      'dispose a',
      'dispose b',
      'dispose',
    ]);
  });

  it('throws on take after dispose', async () => {
    const [shared, handle] = makeAsyncShared(dummyResource);
    await handle.disposeAsync();

    // Clone after dispose should fail
    expect(() => shared.take()).toThrow();
  });

  it('reveals isDisposed status', async () => {
    const [shared, handle] = makeAsyncShared(dummyResource);
    expect(shared.isDisposed).toBe(false);

    await handle.disposeAsync();
    expect(shared.isDisposed).toBe(true);
  });
});

describe('AsyncSharedHandle', () => {
  it('throws on double dispose', async () => {
    const [_, handle] = makeAsyncShared(dummyResource);
    await handle.disposeAsync();

    // Second dispose should fail
    await expect(handle.disposeAsync()).rejects.toThrow();
  });

  it('reveals isDisposed status', async () => {
    const [_, handle] = makeAsyncShared(dummyResource);
    expect(handle.isDisposed).toBe(false);

    await handle.disposeAsync();
    expect(handle.isDisposed).toBe(true);
  });
});
