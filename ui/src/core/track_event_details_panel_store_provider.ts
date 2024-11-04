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

import {StoreProvider} from '../public/serialization';
import {ZodType, ZodTypeDef} from 'zod';
import {Store, createStore} from '../base/store';
import {TrackEventSelectionImpl} from './selection_manager';

export class TrackEventDetailsPanelStoreProvider implements StoreProvider {
  constructor(
    private selection: TrackEventSelectionImpl,
    private serializedState: unknown,
  ) {}

  makeStore<T>(schema: ZodType<T, ZodTypeDef, T>, initial: T): Store<T> {
    return this.makeStoreWithMigrate((ser) => {
      const res = schema.safeParse(ser);
      if (res.success) {
        return res.data;
      }
      return initial;
    });
  }

  makeStoreWithMigrate<T>(
    migrateFn: (ser: unknown | undefined) => T,
  ): Store<T> {
    const s = createStore(migrateFn(this.serializedState));
    this.selection.store = s;
    return s;
  }
}
