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

import {optimise, isConcreteSelection, NaiveUnionSelection, EmptySelection, EntitySelection, ConcreteSelection, Event} from "./selection";

class MySelection extends EmptySelection implements EntitySelection {
  kind(): string {
    return "MySelection";
  }
}

test('concrete: filter', async () => {
  //const a: Event = {
  //  id: "a",
  //  pid: 42,
  //};
  //const b: Event = {
  //  id: "b",
  //  pid: 43,
  //};
  // TODO
  //
  //const selection = new ConcreteSelection([a, b]);
  //const count = await selection.count();
  //expect(count).toBe(2);
});

test('concrete: count', async () => {
  const a: Event = {
    id: "a",
  };
  const b: Event = {
    id: "b",
  };
  const selection = new ConcreteSelection([a, b]);
  const count = await selection.count();
  expect(count).toBe(2);
});

test('union of nothing is empty', async () => {
  const selection = new NaiveUnionSelection();
  const isEmpty = await selection.isEmpty();
  expect(isEmpty).toBe(true);
});

test('optimisation: empty is empty', () => {
  expect(optimise(EmptySelection.get())).toBe(EmptySelection.get());
});

test('optimisation: zero event can create is empty', () => {
  const s = new ConcreteSelection([]);
  expect(optimise(s)).toBe(EmptySelection.get());
});

test('optimisation: union of nothing is the empty set', () => {
  const selection = new NaiveUnionSelection();
  const optimised = optimise(selection);
  expect(optimised).toBe(EmptySelection.get());
});

test('optimisation: empty union anything is anything', () => {
  const a = EmptySelection.get();
  const b = new MySelection();
  expect(a.union(b)).toBe(b);
});

test('optimisation: empty intersect anything is empty', () => {
  const a = EmptySelection.get();
  const b = new MySelection();
  expect(a.intersect(b)).toBe(a);
});

test('optimisation: union of concrete sets is concrete', () => {
  const aEvent: Event = {
    id: "a",
  };
  const bEvent: Event = {
    id: "b",
  };
  const a = new ConcreteSelection([aEvent]);
  const b = new ConcreteSelection([bEvent]);

  const optimised = a.union(b);
  expect(isConcreteSelection(optimised)).toBe(true);
});

test('optimisation: duped events are not counted twice', async() => {
  const aEvent: Event = {
    id: "a",
  };
  const a = new ConcreteSelection([aEvent]);
  const b = new ConcreteSelection([aEvent]);

  const optimised = a.union(b);
  expect(await optimised.count()).toBe(1);
});


