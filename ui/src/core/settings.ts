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

import {runValidator, Validator} from '../base/validators';

// This file should not import anything from core/.
// Since the settings will be used from ~everywhere and the are
// "statically" initialized (i.e. files construct Settings at import
// time) if this file starts importing anything we will quickly run
// into issues with initialization order which will be a pain.
//
// It's fine to import stuff from base/. base/ can't depend on core/ so
// there is no way to get into trouble there.

export interface Setting<T> {
  // A unique identifier for this setting:
  // "dev.perfetto.magicSorting"
  readonly id: string;

  // Typically the type of the setting as a string. e.g. 'boolean',
  // 'string[]' etc.
  readonly type: SettingType<T>;

  // The name of the setting the user sees:
  // "New track sorting algorithm"
  readonly name: string;

  // A longer description which is displayed to the user:
  // "Sort tracks using an embedded tfLite model based on your expression"
  readonly description?: string;

  // The setting's default value.
  // If !setting.isOverridden() then setting.get() === setting.defaultValue
  readonly defaultValue: T;

  // Get the current value of the setting.
  get(): T;

  // Override the setting and persist the new value.
  set(value: T): void;

  // If the setting has been overridden.
  // Note: A setting can be overridden to its default value.
  isOverridden(): boolean;

  // Reset the setting to its default value.
  reset(): void;

  // Get a JSON snippet for this setting suitable for pasting into the
  // settings page.
  asJson(): string;
}

type SettingType<T> = [T] extends [boolean] ?
    'boolean' :
    ([T] extends [string[]] ? 'string[]' : 'unknown');

interface SettingArgs<T> {
  id: string;
  type: SettingType<T>;
  defaultValue: T;
  name?: string;
  description: string;
  validator: Validator<T>;
}

interface SettingsDict {
  [key: string]: unknown;
}

export function isBooleanSetting(s: Setting<unknown>|
                                 Setting<boolean>): s is Setting<boolean> {
  return s.type === 'boolean';
}

function isObject(o: unknown): o is object {
  const type = typeof o;
  return type === 'function' || type === 'object' && !!o;
}

function isSettingsDict(o: unknown): o is SettingsDict {
  return isObject(o);
}

class Settings {
  private storage: SettingsStorage;
  private pending?: string;
  private registered: Map<string, SettingImpl<unknown>>;

  constructor(storage: SettingsStorage) {
    this.storage = storage;
    this.registered = new Map();
  }

  register<T>(args: SettingArgs<T>): Setting<T> {
    const id = args.id;
    if (this.registered.has(id)) {
      throw new Error(`Setting with id "${id}" is already registered.`);
    }
    const setting = new SettingImpl<T>(this, args);
    this.registered.set(id, setting);
    return setting;
  }

  allSettings(): Setting<unknown>[] {
    const settings = [...this.registered.values()];
    settings.sort((a, b) => a.name.localeCompare(b.name));
    return settings;
  }

  isOverridden<T>(setting: SettingImpl<T>): boolean {
    const j = this.load();
    const value = j[setting.id];
    return value !== undefined;
  }

  get<T>(setting: SettingImpl<T>): T {
    const j = this.load();
    const value = j[setting.id];
    if (value === undefined) {
      return setting.defaultValue;
    } else {
      const result = runValidator(setting.validator, value);
      if (result.valid) {
        return result.result;
      } else {
        // It should not be possible for this to fail since load()
        // checks the whole settings map.
        throw Error(`Unexpected error validating setting ${setting.id}`);
      }
    }
  }

  set<T>(setting: SettingImpl<T>, value: T): void {
    const j = this.load();
    j[setting.id] = value;
    this.save(j);
  }

  delete<T>(setting: SettingImpl<T>): T {
    const j = this.load();
    delete j[setting.id];
    this.save(j);
    return setting.defaultValue;
  }

  load(): SettingsDict {
    return this.validate(this.loadRaw()) || {};
  }

  save(dict: SettingsDict): void {
    this.saveRaw(JSON.stringify(dict, null, 2));
  }

  loadRaw(): string {
    return this.storage.load() || '{}';
  }

  saveRaw(raw: string): void {
    this.storage.save(raw);
  }

  isPending(): boolean {
    return this.pending !== undefined;
  }

  loadPending(): string {
    if (this.pending) {
      return this.pending;
    }
    return this.loadRaw();
  }

  savePending(text: string): boolean {
    if (this.validate(text) !== null) {
      this.saveRaw(text);
      this.pending = undefined;
      return true;
    }
    this.pending = text;
    return false;
  }

  validate(text: string): SettingsDict|null {
    let raw;
    try {
      raw = JSON.parse(text) as unknown;
    } catch (e) {
      return null;
    }

    if (!isSettingsDict(raw)) {
      return null;
    }

    for (const [id, setting] of this.registered.entries()) {
      const value = raw[id];
      if (value !== undefined) {
        const result = runValidator(setting.validator, value);
        if (!result.valid) {
          return null;
        }
      }
    }

    return raw;
  }
}

class SettingImpl<T> implements Setting<T> {
  readonly registry: Settings;
  readonly id: string;
  readonly type: SettingType<T>;
  readonly name: string;
  readonly description: string;
  readonly defaultValue: T;
  readonly validator: Validator<T>;

  constructor(registry: Settings, args: SettingArgs<T>) {
    this.registry = registry;
    this.id = args.id;
    this.name = args.name || args.id;
    this.description = args.description;
    this.defaultValue = args.defaultValue;
    this.validator = args.validator;
    this.type = args.type;
  }

  get(): T {
    return this.registry.get(this);
  }

  set(value: T): void {
    this.registry.set(this, value);
  }

  reset(): T {
    return this.registry.delete(this);
  }

  isOverridden(): boolean {
    return this.registry.isOverridden(this);
  }

  asJson(): string {
    return `"${this.id}": ${JSON.stringify(this.get())}`;
  }
}

export interface SettingsStorage {
  save(data: string): void;
  load(): string|null;
}

class LocalSettingsStorage implements SettingsStorage {
  static KEY = 'perfettoSettings';

  load(): string|null {
    return localStorage.getItem(LocalSettingsStorage.KEY);
  }

  save(s: string): void {
    localStorage.setItem(LocalSettingsStorage.KEY, s);
  }
}

export const SettingsForTesting = Settings;
export const settings = new Settings(new LocalSettingsStorage());
