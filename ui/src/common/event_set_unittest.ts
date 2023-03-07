// Copyright (C) 2022 The Android Open Source Project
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

import {
  c,
  ConcreteEventSet,
  EmptyEventSet,
  eq,
  Event,
  EventSet,
  isConcreteEventSet,
  NaiveUnionEventSet,
  optimise,
  v,
  cmpFromExpr,
  cmpFromSort,
  Direction,
} from './event_set';

class MyEventSet extends EmptyEventSet implements EventSet {}

test('EventSet > cmpFromExpr > simple', () => {
  const a: Event = {
    id: 'a',
    x: 0,
  };
  const b: Event = {
    id: 'b',
    x: 42,
  };
  const c: Event = {
    id: 'c',
    x: 0,
  };

  const cmp = cmpFromExpr(v('x'));
  expect(cmp(a, b)).toEqual(-1);
  expect(cmp(a, a)).toEqual(0);
  expect(cmp(b, a)).toEqual(1);
  expect(cmp(a, c)).toEqual(0);
});

test('EventSet > cmpFromExpr > kinds', () => {
  const nullEvent: Event = {
    id: 'nullEvent',
    x: null,
  };
  const sevenEvent: Event = {
    id: 'sevenEvent',
    x: 7,
  };
  const oneEvent: Event = {
    id: 'oneEvent',
    x: 1,
  };
  const zeroEvent: Event = {
    id: 'zeroEvent',
    x: 0,
  };
  const trueEvent: Event = {
    id: 'trueEvent',
    x: true,
  };
  const falseEvent: Event = {
    id: 'falseEvent',
    x: false,
  };
  const aardvarkEvent: Event = {
    id: 'aardvarkEvent',
    x: 'aardvark',
  };
  const zigguratEvent: Event = {
    id: 'zigguratEvent',
    x: 'ziggurat',
  };

  const cmp = cmpFromExpr(v('x'));

  // Everything is equal to itself:
  expect(cmp(nullEvent, nullEvent)).toEqual(0);
  expect(cmp(sevenEvent, sevenEvent)).toEqual(0);
  expect(cmp(oneEvent, oneEvent)).toEqual(0);
  expect(cmp(zeroEvent, zeroEvent)).toEqual(0);
  expect(cmp(falseEvent, falseEvent)).toEqual(0);
  expect(cmp(trueEvent, trueEvent)).toEqual(0);
  expect(cmp(aardvarkEvent, aardvarkEvent)).toEqual(0);
  expect(cmp(zigguratEvent, zigguratEvent)).toEqual(0);

  // one = true, zero = false:
  expect(cmp(oneEvent, trueEvent)).toEqual(0);
  expect(cmp(zeroEvent, falseEvent)).toEqual(0);

  // 0 < 1 < 7
  expect(cmp(zeroEvent, oneEvent)).toEqual(-1);
  expect(cmp(sevenEvent, oneEvent)).toEqual(1);

  // aardvark < ziggurat
  expect(cmp(aardvarkEvent, zigguratEvent)).toEqual(-1);

  // null < numbers < strings
  expect(cmp(nullEvent, falseEvent)).toEqual(-1);
  expect(cmp(aardvarkEvent, sevenEvent)).toEqual(1);
});

test('EventSet > cmpFromSort', () => {
  const aardvarkEvent: Event = {
    id: 'aardvarkEvent',
    x: 'aardvark',
  };
  const zigguratEvent: Event = {
    id: 'zigguratEvent',
    x: 'ziggurat',
  };
  const purpleEvent: Event = {
    id: 'purpleEvent',
    x: 'purple',
  };

  const cmpAsc = cmpFromSort({
    expression: v('x'),
    direction: Direction.Ascending,
  });

  expect(cmpAsc(aardvarkEvent, purpleEvent)).toEqual(-1);
  expect(cmpAsc(zigguratEvent, purpleEvent)).toEqual(1);

  const cmpDesc = cmpFromSort({
    expression: v('x'),
    direction: Direction.Descending,
  });

  expect(cmpDesc(aardvarkEvent, purpleEvent)).toEqual(1);
  expect(cmpDesc(zigguratEvent, purpleEvent)).toEqual(-1);
});

test('EventSet > ConcreteEventSet > filter', async () => {
  const a: Event = {
    id: 'a',
    pid: 42,
  };
  const b: Event = {
    id: 'b',
    pid: 43,
  };
  const input = ConcreteEventSet.create([a, b]);
  const filtered = input.filter(eq(v('pid'), c(42)));
  const expected = await filtered.materialise();
  expect(expected.events).toEqual([a]);
});

test('EventSet > ConcreteEventSet > materialise', async () => {
  const a: Event = {
    id: 'a',
    foo: 1,
  };
  const b: Event = {
    id: 'b',
    foo: 2,
  };
  const c: Event = {
    id: 'c',
    foo: 3,
  };
  const d: Event = {
    id: 'd',
    foo: 4,
  };
  const e: Event = {
    id: 'e',
    foo: 5,
  };

  const input = ConcreteEventSet.create([a, b, c, d, e]);
  const expected = await input.materialise(['foo'], 1, 3);
  expect(expected.events).toEqual([
    { id: 'b', foo: 2 },
    { id: 'c', foo: 3 },
    { id: 'd', foo: 4 },
  ]);
});

test('EventSet > Sorting > Naive', async () => {
  const a: Event = {
    id: 'a',
    pid: 1,
  };
  const b: Event = {
    id: 'b',
    pid: 2,
  };
  const c: Event = {
    id: 'c',
    pid: 3,
  };

  const input = ConcreteEventSet.create([c, a, b]);
  const sorted = input.sort({
    expression: v('pid'),
    direction: Direction.Ascending,
  });
  const expected = await sorted.materialise();
  expect(expected.events).toEqual([a, b, c]);
});

test('EventSet > concrete: count', async () => {
  const a: Event = {
    id: 'a',
  };
  const b: Event = {
    id: 'b',
  };
  const eventSet = ConcreteEventSet.create([a, b]);
  const count = await eventSet.count();
  expect(count).toBe(2);
});

test('EventSet > union of nothing is empty', async () => {
  const eventSet = new NaiveUnionEventSet();
  const isEmpty = await eventSet.isEmpty();
  expect(isEmpty).toBe(true);
});

test('EventSet > optimisation: empty is empty', () => {
  expect(optimise(EmptyEventSet.get())).toBe(EmptyEventSet.get());
});

test('EventSet > optimisation: zero event can create is empty', () => {
  const s = ConcreteEventSet.create([]);
  expect(optimise(s)).toBe(EmptyEventSet.get());
});

test('EventSet > optimisation: union of nothing is the empty set', () => {
  const eventSet = new NaiveUnionEventSet();
  const optimised = optimise(eventSet);
  expect(optimised).toBe(EmptyEventSet.get());
});

test('EventSet > optimisation: empty union anything is anything', () => {
  const a = EmptyEventSet.get();
  const b = new MyEventSet();
  expect(a.union(b)).toBe(b);
});

test('EventSet > optimisation: empty intersect anything is empty', () => {
  const a = EmptyEventSet.get();
  const b = new MyEventSet();
  expect(a.intersect(b)).toBe(a);
});

test('EventSet > optimisation: union of concrete sets is concrete', () => {
  const aEvent: Event = {
    id: 'a',
  };
  const bEvent: Event = {
    id: 'b',
  };
  const a = ConcreteEventSet.create([aEvent]);
  const b = ConcreteEventSet.create([bEvent]);

  const optimised = a.union(b);
  expect(isConcreteEventSet(optimised)).toBe(true);
});

test('EventSet > optimisation: duped events are not counted twice', async () => {
  const aEvent: Event = {
    id: 'a',
  };
  const a = ConcreteEventSet.create([aEvent]);
  const b = ConcreteEventSet.create([aEvent]);

  const optimised = a.union(b);
  expect(await optimised.count()).toBe(1);
});
