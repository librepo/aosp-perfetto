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

import {ZodType, ZodTypeDef} from 'zod';
import {Store} from '../base/store';
import {StoreProvider} from '../public/serialization';
import {TraceImpl} from './trace_impl';

export class PluginStoreProviderImpl implements StoreProvider {
  constructor(
    private traceCtx: TraceImpl,
    private pluginId: string,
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
    return this.traceCtx
      .getPluginStoreForSerialization()
      .createSubStore([this.pluginId], migrateFn);
  }
}
