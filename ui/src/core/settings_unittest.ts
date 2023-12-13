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

import {SettingsForTesting as Settings, SettingsStorage} from './settings';

class TestSettingsStorage implements SettingsStorage {
  s: string|null = null;

  constructor(s?: string) {
    if (s !== undefined) {
      this.s = s;
    }
  }

  load(): string|null {
    return this.s;
  }

  save(s: string): void {
    this.s = s;
  }
}

// test('getJson', () => {
//   const settings = new Settings(new TestSettingsStorage());
//   // const mySetting = settings.register({
//   //  id: 'mySetting',
//   //  defaultValue: false,
//   //  description: '',
//   // });
//   expect(settings.loadRaw()).toEqual(`{
//   "foo": "bar",
// }`);
// });

test('loadRaw empty', () => {
  const settings = new Settings(new TestSettingsStorage());
  expect(settings.loadRaw()).toEqual('{}');
});

test('saveRaw', () => {
  const settings = new Settings(new TestSettingsStorage());
  settings.saveRaw('{}');
  expect(settings.loadRaw()).toEqual('{}');
  settings.saveRaw('{   }');
  expect(settings.loadRaw()).toEqual('{   }');
});

test('boolan setting metadata', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: true,
    name: 'New track sorting algorithm',
    description: 'Sort tracks using an embedded tfLite model.',
  });
  expect(mySetting.defaultValue).toEqual(true);
  expect(mySetting.id).toEqual('mySetting');
  expect(mySetting.name).toEqual('New track sorting algorithm');
  expect(mySetting.description)
      .toEqual('Sort tracks using an embedded tfLite model.');
});

test('boolean setting default', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: false,
    description: '',
  });
  expect(mySetting.get()).toEqual(false);
  expect(mySetting.isOverridden()).toEqual(false);
});

test('boolean setting override', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: false,
    description: '',
  });
  settings.saveRaw('{"mySetting": true}');
  expect(mySetting.isOverridden()).toEqual(true);
  expect(mySetting.get()).toEqual(true);
});

test('boolean setting override to default', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: false,
    description: '',
  });
  settings.saveRaw('{"mySetting": false}');
  expect(mySetting.isOverridden()).toEqual(true);
  expect(mySetting.get()).toEqual(false);
});

test('boolean setting reset', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: false,
    description: '',
  });
  settings.saveRaw('{"mySetting": true}');
  mySetting.reset();
  expect(mySetting.isOverridden()).toEqual(false);
  expect(mySetting.get()).toEqual(false);
  expect(settings.loadRaw()).toEqual('{}');
});

test('boolean setting set', () => {
  const settings = new Settings(new TestSettingsStorage());
  const mySetting = settings.register({
    id: 'mySetting',
    defaultValue: false,
    description: '',
  });
  mySetting.set(true);
  expect(mySetting.isOverridden()).toEqual(true);
  expect(mySetting.get()).toEqual(true);
  expect(settings.loadRaw()).toEqual('{\n  "mySetting": true\n}');
});

test('load junk', () => {
  const settings = new Settings(new TestSettingsStorage('junk'));
  expect(settings.load()).toEqual({});
});

test('load non-object', () => {
  const settings = new Settings(new TestSettingsStorage('"Hello, world!"'));
  expect(settings.load()).toEqual({});
});

test('load pending happy path', () => {
  const settings = new Settings(new TestSettingsStorage());
  expect(settings.isPending()).toEqual(false);
  expect(settings.loadPending()).toEqual('{}');
  expect(settings.savePending('{   }')).toEqual(true);
  expect(settings.loadPending()).toEqual('{   }');
  expect(settings.isPending()).toEqual(false);
});

test('load pending sad path', () => {
  const settings = new Settings(new TestSettingsStorage());
  expect(settings.savePending('junk')).toEqual(false);
  expect(settings.loadPending()).toEqual('junk');
  expect(settings.isPending()).toEqual(true);
});

test('registering the same setting twice is an error', () => {
  const settings = new Settings(new TestSettingsStorage());
  settings.register({
    id: 'foo',
    defaultValue: false,
    description: '',
  });
  expect(() => settings.register({
    id: 'foo',
    defaultValue: false,
    description: '',
  })).toThrow('Setting with id "foo" is already registered.');
});

test('can get all settings', () => {
  const settings = new Settings(new TestSettingsStorage());
  const foo = settings.register({
    id: 'foo',
    defaultValue: false,
    description: '',
  });
  const bar = settings.register({
    id: 'bar',
    defaultValue: false,
    description: '',
  });
  expect(settings.allSettings()).toEqual([bar, foo]);
});


//
// test('can override', () => {
//  const flags = new Flags(new TestFlagStore());
//  const foo = flags.register({
//    id: 'foo',
//    defaultValue: false,
//    description: '',
//  });
//  foo.set(true);
//  expect(foo.isOverridden()).toEqual(true);
//  expect(foo.get()).toEqual(true);
// });
//
// test('overrides are persisted', () => {
//  const store = new TestFlagStore();
//  const flagsA = new Flags(store);
//  const fooA = flagsA.register({
//    id: 'foo',
//    defaultValue: true,
//    description: 'some description',
//  });
//
//  fooA.set(true);
//
//  const flagsB = new Flags(store);
//  const fooB = flagsB.register({
//    id: 'foo',
//    defaultValue: false,
//    description: 'a new description',
//  });
//
//  expect(fooB.get()).toEqual(true);
//  expect(fooB.isOverridden()).toEqual(true);
// });
//
// test('flags can be reset', () => {
//  const flags = new Flags(new TestFlagStore());
//  const foo = flags.register({
//    id: 'foo',
//    defaultValue: false,
//    description: 'some description',
//  });
//
//  foo.set(false);
//  foo.reset();
//  expect(foo.get()).toEqual(false);
//  expect(foo.isOverridden()).toEqual(false);
// });
//
// test('corrupt store is ignored', () => {
//  class Store {
//    load(): object {
//      return {'foo': 'bad state'};
//    }
//
//    save(_: object): void {}
//  }
//  const flags = new Flags(new Store());
//  const foo = flags.register({
//    id: 'foo',
//    defaultValue: false,
//    description: 'some description',
//  });
//
//  expect(foo.isOverridden()).toEqual(false);
// });
