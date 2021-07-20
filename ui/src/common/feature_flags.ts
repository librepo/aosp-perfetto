// Copyright (C) 2021 The Android Open Source Project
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

interface FlagSettings {
  defaultValue: boolean;
  description: string;
  niceName?: string;
}

enum OverrideState {
  DEFAULT = 'DEFAULT',
  TRUE = 'OVERRIDE_TRUE',
  FALSE = 'OVERRIDE_FALSE',
}

export interface FlagStore {
  load(): object;
  save(o: object): void;
}

interface FlagOverrides {
  [k: string]: OverrideState;
}

function isFlagOverrides(o: object): o is FlagOverrides {
  const states =
      [OverrideState.TRUE.toString(), OverrideState.FALSE.toString()];
  for (const [k, v] of Object.entries(o)) {
    console.log(o, k, v);
    if (typeof k !== 'string' || typeof v !== 'string' || !states.includes(v)) {
      return false;
    }
  }
  return true;
}

class Flags {
  private store: FlagStore;
  private flags: Map<string, FlagImpl>;
  private overrides: FlagOverrides;

  constructor(store: FlagStore) {
    this.store = store;
    this.flags = new Map();
    this.overrides = {};
    this.load();
  }

  register(name: string, settings: FlagSettings): Flag {
    if (this.flags.has(name)) {
      throw new Error(`Flag with name "${name}" is already registered.`);
    }

    const saved = this.overrides[name];
    const state = saved === undefined ? OverrideState.DEFAULT : saved;
    const flag = new FlagImpl(this, name, state, settings);
    this.flags.set(name, flag);
    return flag;
  }

  allFlags(): Flag[] {
    return [...this.flags.values()];
  }

  resetAll() {
    for (const flag of this.flags.values()) {
      flag.state = OverrideState.DEFAULT;
    }
    this.save();
  }

  load(): void {
    const o = this.store.load();
    if (isFlagOverrides(o)) {
      this.overrides = o;
    }
  }

  save(): void {
    for (const flag of this.flags.values()) {
      if (flag.isOverridden()) {
        this.overrides[flag.name] = flag.state;
      } else {
        delete this.overrides[flag.name];
      }
    }

    this.store.save(this.overrides);
  }
}

export interface Flag {
  readonly name: string;
  readonly niceName: string;
  readonly description: string;
  readonly defaultValue: boolean;
  get(): boolean;
  override(value: boolean): void;
  isOverridden(): boolean;
  reset(): void;
}

class FlagImpl implements Flag {
  registry: Flags;
  state: OverrideState;

  readonly name: string;
  readonly niceName: string;
  readonly description: string;
  readonly defaultValue: boolean;

  constructor(
      registry: Flags, name: string, state: OverrideState,
      settings: FlagSettings) {
    this.registry = registry;
    this.name = name;
    this.state = state;
    this.description = settings.description;
    this.defaultValue = settings.defaultValue;
    this.niceName = settings.niceName || name;
  }

  get(): boolean {
    switch (this.state) {
      case OverrideState.TRUE:
        return true;
      case OverrideState.FALSE:
        return false;
      case OverrideState.DEFAULT:
      default:
        return this.defaultValue;
    }
  }

  override(value: boolean): void {
    const next = value ? OverrideState.TRUE : OverrideState.FALSE;
    if (this.state === next) {
      return;
    }
    this.state = next;
    this.registry.save();
  }

  reset() {
    this.state = OverrideState.DEFAULT;
    this.registry.save();
  }

  isOverridden(): boolean {
    return this.state !== OverrideState.DEFAULT;
  }
}

class LocalStorageStore implements FlagStore {
  static KEY = 'perfettoFeatureFlags';

  load(): object {
    const s = localStorage.getItem(LocalStorageStore.KEY);
    if (s === null) {
      return {};
    }
    try {
      return JSON.parse(s);
    } catch (e) {
      return {};
    }
  }

  save(o: object): void {
    const s = JSON.stringify(o);
    localStorage.setItem(LocalStorageStore.KEY, s);
  }
}

export const FlagsForTesting = Flags;
export const flags = new Flags(new LocalStorageStore());
