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
  v
} from './selection';

class MyEventSet extends EmptyEventSet implements EventSet {}

test('concrete: filter', async () => {
  const a: Event = {
    id: 'a',
    pid: 42,
  };
  const b: Event = {
    id: 'b',
    pid: 43,
  };
  const input = new ConcreteEventSet([a, b]);
  const filtered = input.filter(eq(v('pid'), c('42')));
  const expected = await filtered.materialise();
  expect(expected.events).toEqual([a]);
});

test('concrete: count', async () => {
  const a: Event = {
    id: 'a',
  };
  const b: Event = {
    id: 'b',
  };
  const eventSet = new ConcreteEventSet([a, b]);
  const count = await eventSet.count();
  expect(count).toBe(2);
});

test('union of nothing is empty', async () => {
  const eventSet = new NaiveUnionEventSet();
  const isEmpty = await eventSet.isEmpty();
  expect(isEmpty).toBe(true);
});

test('optimisation: empty is empty', () => {
  expect(optimise(EmptyEventSet.get())).toBe(EmptyEventSet.get());
});

test('optimisation: zero event can create is empty', () => {
  const s = new ConcreteEventSet([]);
  expect(optimise(s)).toBe(EmptyEventSet.get());
});

test('optimisation: union of nothing is the empty set', () => {
  const eventSet = new NaiveUnionEventSet();
  const optimised = optimise(eventSet);
  expect(optimised).toBe(EmptyEventSet.get());
});

test('optimisation: empty union anything is anything', () => {
  const a = EmptyEventSet.get();
  const b = new MyEventSet();
  expect(a.union(b)).toBe(b);
});

test('optimisation: empty intersect anything is empty', () => {
  const a = EmptyEventSet.get();
  const b = new MyEventSet();
  expect(a.intersect(b)).toBe(a);
});

test('optimisation: union of concrete sets is concrete', () => {
  const aEvent: Event = {
    id: 'a',
  };
  const bEvent: Event = {
    id: 'b',
  };
  const a = new ConcreteEventSet([aEvent]);
  const b = new ConcreteEventSet([bEvent]);

  const optimised = a.union(b);
  expect(isConcreteEventSet(optimised)).toBe(true);
});

test('optimisation: duped events are not counted twice', async () => {
  const aEvent: Event = {
    id: 'a',
  };
  const a = new ConcreteEventSet([aEvent]);
  const b = new ConcreteEventSet([aEvent]);

  const optimised = a.union(b);
  expect(await optimised.count()).toBe(1);
});
