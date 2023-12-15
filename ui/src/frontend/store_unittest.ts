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

import {Draft} from 'immer';

import {createStore} from './store';
import {using} from '../base/disposable';

interface Bar {
  value: number;
}

interface Foo {
  counter: number;
  nested: Bar;
}

interface State {
  foo: Foo;
}

const initialState: State = {
  foo: {
    counter: 0,
    nested: {
      value: 42,
    },
  },
};

describe('store', () => {
  it('can initialise', () => {
    const store = createStore(initialState);
    expect(store.state).toEqual(initialState);
  });

  test('old state !== state after edits', () => {
    const store = createStore(initialState);
    store.edit((draft) => {
      draft.foo.nested.value = 88;
    });
    expect(store.state).not.toEqual(initialState);
  });

  it('can edit', () => {
    const store = createStore(initialState);
    store.edit((draft) => {
      draft.foo.counter += 1;
    });

    expect(store.state).toEqual({
      ...initialState,
      foo: {
        ...initialState.foo,
        counter: 1,
      },
    });
  });

  it('can take multiple edits', () => {
    const store = createStore(initialState);
    const callback = jest.fn();

    store.subscribe(callback);

    store.edit([
      (draft) => {
        draft.foo.counter += 1;
      },
      (draft) => {
        draft.foo.nested.value += 1;
      },
    ]);

    expect(callback).toHaveBeenCalledTimes(1);
    expect(callback).toHaveBeenCalledWith(
        {
          foo: {
            counter: 1,
            nested: {
              value: 43,
            },
          },
        },
        initialState);

    expect(store.state).toEqual({
      foo: {
        counter: 1,
        nested: {
          value: 43,
        },
      },
    });
  });

  it('can support a huge number of edits', () => {
    const store = createStore(initialState);
    const N = 100_000;
    const edits = Array(N).fill((draft: Draft<State>) => {
      draft.foo.counter++;
    });
    store.edit(edits);
    expect(store.state.foo.counter).toEqual(N);
  });

  it('notifies subscribers', () => {
    const store = createStore(initialState);
    const callback = jest.fn();

    store.subscribe(callback);

    store.edit((draft) => {
      draft.foo.counter += 1;
    });

    expect(callback).toHaveBeenCalledTimes(1);
    expect(callback).toHaveBeenCalledWith(
        {
          foo: {
            ...initialState.foo,
            counter: 1,
          },
        },
        initialState);
  });

  it('does not notify unsubscribed subscribers', () => {
    const store = createStore(initialState);
    const callback = jest.fn();

    // Subscribe then immediately unsubscribe
    using(store.subscribe(callback));

    // Make an arbitrary edit
    store.edit((draft) => {
      draft.foo.counter += 1;
    });

    expect(callback).not.toHaveBeenCalled();
  });

  it('immutable [in]equality works', () => {
    const store = createStore(initialState);
    const before = store.state;

    store.edit((draft) => {
      draft.foo.counter += 1;
    });

    const after = store.state;

    // Something has changed so root should not equal
    expect(before).not.toBe(after);

    // foo has changed so should not equal
    expect(before.foo).not.toBe(after.foo);

    // nested has not changed and so should be the before version.
    expect(before.foo.nested).toBe(after.foo.nested);
  });
});

describe('proxy store', () => {
  it('can initialise and edit', () => {
    const store = createStore(initialState);
    const proxyStore = store.createProxy<Foo>(['foo'], (x) => x as Foo);

    proxyStore.edit((draft) => {
      draft.counter += 1;
    });

    expect(proxyStore.state).toEqual({
      counter: 1,
      nested: {
        value: 42,
      },
    });
  });

  it('can create more proxies and edit', () => {
    const store = createStore(initialState);
    const fooState = store.createProxy<Foo>(['foo'], (x) => x as Foo);
    const nestedStore = fooState.createProxy<Bar>(['nested'], (x) => x as Bar);

    nestedStore.edit((draft) => {
      draft.value += 1;
    });

    expect(nestedStore.state).toEqual({
      value: 43,
    });
  });

  it('notifies subscribers', () => {
    const store = createStore(initialState);
    const proxyStore = store.createProxy<Foo>(['foo'], (x) => x as Foo);
    const callback = jest.fn();

    proxyStore.subscribe(callback);

    proxyStore.edit((draft) => {
      draft.counter += 1;
    });

    expect(callback).toHaveBeenCalledTimes(1);
    expect(callback).toHaveBeenCalledWith(
        {
          ...initialState.foo,
          counter: 1,
        },
        initialState.foo);
  });

  it('does not notify unsubscribed subscribers', () => {
    const store = createStore(initialState);
    const proxyStore = store.createProxy<Foo>(['foo'], (x) => x as Foo);
    const callback = jest.fn();

    // Subscribe then immediately unsubscribe
    using(proxyStore.subscribe(callback));

    // Make an arbitrary edit
    proxyStore.edit((draft) => {
      draft.counter += 1;
    });

    expect(callback).not.toHaveBeenCalled();
  });

  it('throws when path is invalid', () => {
    const store = createStore(initialState);

    expect(() => {
      // This path is missing - baz doesn't exist in State
      const fooStore = store.createProxy<Foo>(['baz', 'quux'], (x) => x as Foo);
      fooStore.state;
    }).toThrow(TypeError);
  });

  it('throws on edit when target node doesn\'t exist', () => {
    const store = createStore(initialState);

    // This target node is missing - baz doesn't exist in State
    const proxyStore = store.createProxy<Foo>(['baz'], (x) => x as Foo);

    expect(() => {
      proxyStore.edit((draft) => {
        draft.counter += 1;
      });
    }).toThrow(TypeError);
  });

  // Note: This currently doesn't work on proxy store, mods made from the root
  // store are not relayed to proxy store subscribers.
  // TODO(stevegolton): Fix this.
  it.skip('notifies when relevant edits are made from root store', () => {
    const store = createStore(initialState);
    const proxyStore = store.createProxy<Foo>(['foo'], (x) => x as Foo);
    const callback = jest.fn();

    // Subscribe on the proxy store
    proxyStore.subscribe(callback);

    // Edit the root store
    store.edit((draft) => {
      draft.foo.counter++;
    });

    // Expect proxy callback called with correct subtree
    expect(callback).toHaveBeenCalled();
    expect(callback).toHaveBeenCalledWith(
        {
          ...initialState.foo,
          counter: 1,
        },
        initialState.foo);
  });

  it('ignores irrelevant edits from the root store', () => {
    const store = createStore(initialState);
    const nestedStore =
        store.createProxy<Bar>(['foo', 'nested'], (x) => x as Bar);
    const callback = jest.fn();

    // Subscribe on the proxy store
    nestedStore.subscribe(callback);

    // Edit an irrelevant subtree on the root store
    store.edit((draft) => {
      draft.foo.counter++;
    });

    // Ensure proxy callback hasn't been called
    expect(callback).not.toHaveBeenCalled();
  });

  it('immutable [in]equality works', () => {
    const store = createStore(initialState);
    const proxyStore = store.createProxy<Foo>(['foo'], (x) => x as Foo);
    const before = proxyStore.state;

    proxyStore.edit((draft) => {
      draft.counter += 1;
    });

    const after = proxyStore.state;

    // something has changed so root should not equal
    expect(before).not.toBe(after);

    // nested has not changed and so should be the before version.
    expect(before.nested).toBe(after.nested);
  });

  it('works when underlying state is undefined', () => {
    interface RootState {
      dict: {[key: string]: unknown}
    }
    interface ProxyState {
      bar: string
    }

    const store = createStore<RootState>({dict: {}});
    const migrate = (init: unknown) => (init ?? {bar: 'bar'}) as ProxyState;
    const proxyStore = store.createProxy(['dict', 'foo'], migrate);

    // Check initial migration works, yet underlying store is untouched
    expect(proxyStore.state.bar).toBe('bar');
    expect(store.state.dict['foo']).toBe(undefined);

    // Check updates work
    proxyStore.edit((draft) => {
      draft.bar = 'baz';
    });
    expect(proxyStore.state.bar).toBe('baz');
    expect((store.state.dict['foo'] as ProxyState).bar).toBe('baz');
  });
});
