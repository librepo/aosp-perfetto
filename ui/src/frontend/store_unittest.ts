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

import {Draft, enablePatches} from 'immer';

import {createStore, dispose} from './store';

// TODO(stevegolton): Do we need to do this?
enablePatches();


interface NestedState {
  value: number;
}

interface Foo {
  counter: number;
  nested: NestedState;
}

interface State {
  foo: Foo;
}

describe('Store', () => {
  const initialState: State = {
    foo: {
      counter: 0,
      nested: {
        value: 42,
      },
    },
  };

  test('initialize state', () => {
    const store = createStore(initialState);
    expect(store.state).toEqual(initialState);
  });

  test('update state', () => {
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

  test('update state by returning new value', () => {
    const store = createStore(initialState);
    const newVal = {
      foo: {
        counter: 123,
        nested: {
          value: 567,
        },
      },
    };

    const patches = store.edit((_draft) => {
      return newVal;
    });

    expect(patches.length).toEqual(1);
    expect(store.state).toEqual(newVal);
  });

  test('subscribe and notify', () => {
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
        initialState,
        [
          {
            op: 'replace',
            path: ['foo', 'counter'],
            value: 1,
          },
        ]);
  });

  test('apply multiple edits', () => {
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
        initialState,
        [
          {
            op: 'replace',
            path: ['foo', 'counter'],
            value: 1,
          },
          {
            op: 'replace',
            path: ['foo', 'nested', 'value'],
            value: 43,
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

  test('unsubscribe', () => {
    const store = createStore(initialState);
    const callback = jest.fn();

    // Subscribe then immediately unsubscribe
    const unsub = store.subscribe(callback);

    // We can use 'using' here when it lands in Typescript 5.2
    unsub[dispose]();

    store.edit((draft) => {
      draft.foo.counter += 1;
    });

    expect(callback).not.toHaveBeenCalled();
  });

  test('proxy store for foo state', () => {
    const store = createStore(initialState);
    const fooState = store.createProxy<Foo>(['foo']);

    fooState.edit((draft) => {
      draft.counter += 1;
    });

    expect(fooState.state).toEqual({
      counter: 1,
      nested: {
        value: 42,
      },
    });
  });

  test('proxy when path doesn\'t exist', () => {
    const store = createStore(initialState);

    // This path is incorrect - baz doesn't exist in Foo
    const fooState = store.createProxy<Foo>(['baz']);

    expect(() => {
      fooState.edit((draft) => {
        draft.counter += 1;
      });
    }).toThrowError();
  });

  test('proxy store nested', () => {
    const store = createStore(initialState);
    const fooState = store.createProxy<Foo>(['foo']);
    const nestedStore = fooState.createProxy<NestedState>(['nested']);

    nestedStore.edit((draft) => {
      draft.value += 1;
    });

    expect(nestedStore.state).toEqual({
      value: 43,
    });
  });

  test('update proxy store state by returning new value', () => {
    const store = createStore(initialState);
    const fooState = store.createProxy<Foo>(['foo']);

    const newVal = {
      counter: 123,
      nested: {
        value: 567,
      },
    };

    fooState.edit((_draft) => {
      return newVal;
    });

    expect(fooState.state).toEqual(newVal);
  });

  test('dispatch huge number of edits', () => {
    const store = createStore(initialState);
    const edits: any[] = [];
    for (let i = 0; i < 100_000; ++i) {
      edits.push((draft: Draft<State>) => {
        draft.foo.counter++;
      });
    }
    store.edit(edits);
    expect(store.state.foo.counter).toEqual(100_000);
  });
});
