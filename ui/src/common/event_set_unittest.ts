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

import {
  Event,
  EmptyKeySet,
  EventSet,
  KeySet,
  EmptyEventSet,
  isEmptyEventSet,
  ConcreteEventSet,
  isConcreteEventSet,
} from './event_set';

test('EventSet > EmptyEventSet > isEmpty', async () => {
  const events = EmptyEventSet.get();
  expect(await events.isEmpty()).toEqual(true);
  expect(await events.count()).toEqual(0);
});

test('EventSet > EmptyEventSet > isEmptyEventSet', () => {
  const events: EventSet<KeySet> = EmptyEventSet.get();
  expect(isEmptyEventSet(events)).toEqual(true);
});

//test('EventSet > Empty > isEmpty', async () => {
//  const events = EmptyEventSet.get();
//  expect(await events.isEmpty()).toEqual(true);
//  expect(await events.count()).toEqual(0);
//});

test('EventSet > ConcreteEventSet > isEmpty', async () => {
  const event: Event<EmptyKeySet> = {
    id: "foo",
  };
  const empty = new ConcreteEventSet<EmptyKeySet>({}, []);
  const events = new ConcreteEventSet<EmptyKeySet>({}, [event]);
  expect(await empty.isEmpty()).toEqual(true);
  expect(await empty.count()).toEqual(0);
  expect(await events.isEmpty()).toEqual(false);
  expect(await events.count()).toEqual(1);
});

test('EventSet > ConcreteEventSet > isConcreteEventSet', () => {
  expect(isConcreteEventSet(new ConcreteEventSet<EmptyKeySet>({}, []))).toEqual(true);
  expect(isConcreteEventSet(EmptyEventSet.get())).toEqual(false);
});
