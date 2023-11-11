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

import {CachedProxyStore, createStore, ProxyStore} from './store';

interface Nested {
  value: number;
}

interface Foo {
  counter: number;
  nested: Nested;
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

  test('state object is immutable', () => {
    const store = createStore(initialState);
    store.edit((draft) => {
      draft.foo.nested.value = 88;
    });
    expect(store.state).not.toBe(initialState);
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

    store.edit([
      (draft) => {
        draft.foo.counter += 1;
      },
      (draft) => {
        draft.foo.nested.value += 1;
      },
    ]);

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
});

describe('proxy store', () => {
  it('can initialise and edit', () => {
    const store = createStore(initialState);
    const fooStore = new ProxyStore<Foo, typeof initialState>(store, ['foo']);

    fooStore.edit((draft) => {
      draft.counter += 1;
    });

    expect(fooStore.state).toEqual({
      counter: 1,
      nested: {
        value: 42,
      },
    });
  });

  it('can create more proxies and edit', () => {
    const store = createStore(initialState);
    const fooStore = new ProxyStore<Foo, typeof initialState>(store, ['foo']);
    const nestedStore =
        new ProxyStore<Nested, typeof fooStore.state>(fooStore, ['nested']);

    nestedStore.edit((draft) => {
      draft.value += 1;
    });

    expect(nestedStore.state).toEqual({
      value: 43,
    });
  });

  it('throws on state access when path doesn\'t exist', () => {
    const store = createStore(initialState);

    // This path is incorrect - baz doesn't exist in State
    const fooStore = new ProxyStore<Foo, typeof initialState>(store, ['baz']);

    expect(fooStore.state).toEqual(undefined);
  });

  it('throws on edit when path doesn\'t exist', () => {
    const store = createStore(initialState);

    // This path is incorrect - baz doesn't exist in State
    const fooState = new ProxyStore<Foo, typeof initialState>(store, ['baz']);

    expect(() => {
      fooState.edit((draft) => {
        draft.counter += 1;
      });
    }).toThrow(TypeError);
  });
});

describe('cached proxy store', () => {
  it('can initialise and edit', () => {
    const store = createStore(initialState);
    const fooStore = new CachedProxyStore(store, ['foo'], (x) => x as Foo);

    fooStore.edit((draft) => {
      draft.counter += 1;
    });

    expect(fooStore.state).toEqual({
      counter: 1,
      nested: {
        value: 42,
      },
    });
  });

  it('can create more proxies and edit', () => {
    const store = createStore(initialState);
    const fooStore = new CachedProxyStore(store, ['foo'], (x) => x as Foo);
    const nestedStore =
        new CachedProxyStore(fooStore, ['nested'], (x) => x as Nested);

    nestedStore.edit((draft) => {
      draft.value += 1;
    });

    expect(nestedStore.state).toEqual({
      value: 43,
    });
  });

  it('throws on state access when path doesn\'t exist', () => {
    const store = createStore(initialState);

    // This path is incorrect - baz doesn't exist in State
    const fooStore = new CachedProxyStore(store, ['baz'], (x) => x as Foo);

    expect(() => {
      fooStore.state;
    }).not.toThrow();
  });

  it('throws on state access when entire path doesn\'t exist', () => {
    const store = createStore(initialState);

    expect(() => {
      // This path is incorrect - baz doesn't exist in State
      new CachedProxyStore(store, ['baz', 'quux'], (x) => x as Foo);
    }).toThrow(TypeError);
  });

  it('throws on edit when path doesn\'t exist', () => {
    const store = createStore(initialState);

    // This path is incorrect - baz doesn't exist in State
    const fooState =
        new CachedProxyStore(store, ['baz'], (_) => ({counter: 78}));

    expect(() => {
      fooState.edit((draft) => {
        draft.counter += 1;
      });
    }).not.toThrow();
  });
});
