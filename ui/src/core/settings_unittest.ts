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

import {bool, arrayOf, requiredStr} from '../base/validators';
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

describe('Settings', () => {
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
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    expect(() => settings.register({
      id: 'foo',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    })).toThrow('Setting with id "foo" is already registered.');
  });

  test('can get all settings', () => {
    const settings = new Settings(new TestSettingsStorage());
    const foo = settings.register({
      id: 'foo',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    const bar = settings.register({
      id: 'bar',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    expect(settings.allSettings()).toEqual([bar, foo]);
  });
});

describe('Boolean setting', () => {
  test('metadata', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: true,
      name: 'New track sorting algorithm',
      description: 'Sort tracks using an embedded tfLite model.',
      validator: bool(),
    });
    expect(mySetting.defaultValue).toEqual(true);
    expect(mySetting.id).toEqual('mySetting');
    expect(mySetting.name).toEqual('New track sorting algorithm');
    expect(mySetting.description)
        .toEqual('Sort tracks using an embedded tfLite model.');
  });

  test('default', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    expect(mySetting.get()).toEqual(false);
    expect(mySetting.isOverridden()).toEqual(false);
  });

  test('override', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    settings.saveRaw('{"mySetting": true}');
    expect(mySetting.isOverridden()).toEqual(true);
    expect(mySetting.get()).toEqual(true);
  });

  test('override to default', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    settings.saveRaw('{"mySetting": false}');
    expect(mySetting.isOverridden()).toEqual(true);
    expect(mySetting.get()).toEqual(false);
    expect(mySetting.asJson()).toEqual('"mySetting": false');
  });

  test('reset', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    settings.saveRaw('{"mySetting": true}');
    mySetting.reset();
    expect(mySetting.isOverridden()).toEqual(false);
    expect(mySetting.get()).toEqual(false);
    expect(settings.loadRaw()).toEqual('{}');
  });

  test('set', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    mySetting.set(true);
    expect(mySetting.isOverridden()).toEqual(true);
    expect(mySetting.get()).toEqual(true);
    expect(settings.loadRaw()).toEqual('{\n  "mySetting": true\n}');
  });

  test('validation fail', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register({
      id: 'mySetting',
      type: 'boolean',
      defaultValue: false,
      description: '',
      validator: bool(),
    });
    expect(settings.savePending('{"mySetting": 42}')).toEqual(false);
    expect(mySetting.get()).toEqual(false);
  });
});

describe('string[] setting', () => {
  test('default', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register<string[]>({
      id: 'mySetting',
      type: 'string[]',
      defaultValue: [],
      description: '',
      validator: arrayOf(requiredStr),
    });
    expect(mySetting.get()).toEqual([]);
    expect(mySetting.isOverridden()).toEqual(false);
  });

  test('override', () => {
    const settings = new Settings(new TestSettingsStorage());
    const mySetting = settings.register<string[]>({
      id: 'mySetting',
      type: 'string[]',
      defaultValue: [],
      description: '',
      validator: arrayOf(requiredStr),
    });
    settings.saveRaw('{"mySetting": ["a", "b", "c"]}');
    expect(mySetting.isOverridden()).toEqual(true);
    expect(mySetting.get()).toEqual(['a', 'b', 'c']);
  });
});
