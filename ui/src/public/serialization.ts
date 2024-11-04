// Copyright (C) 2024 The Android Open Source Project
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

import {z} from 'zod';
import {Store} from '../base/store';

// Helper class providing a Store<T> object which can be written into
// to persist state across permalinks.
//
// Let's suppose we start with a user who is opening a trace from
// scratch. The lifecycle of this class is as follows:
//  1) The caller calls one of the make* methods *exactly once* which
//     will return a Store<T> object with a fresh T inside.
//  2) This Store<T> object should be written into the caller any time
//     they have state they want to persist across permalinks. The
//     caller should also treat this T as the source of truth (which
//     makes permalink restore much easier).
//  3) When a permalink is created, the contents of the Store<T> will
//     be serialized and placed into the permalink serialized state
//  4) When a permalink restore happens, the caller will call one of
//     make* methods again but this time the returned Store<T> will have
//     the permalink serialized state inside the T.
//  5) Assuming the caller is using the T as the source of truth, this
//     should automatically cause the right thing to be shown to the
//     user.
//
// Note: it's important that callers call at most one make* function per
// instance of StoreProvider: the implementations of this interface will
// each have a unique key associated with them and calling make* multiple
// times will cause undefine behaviour.
export interface StoreProvider {
  // Given a Zod schema `schema` and a pristine instance of T `initial`,
  // returns a Store<T> which either contains the result of deserializing
  // the T from the permalink using `schema` *or* `initial` if there was
  // no permalink or the deserialization was not successful.
  makeStore<T>(schema: z.ZodSchema<T>, initial: T): Store<T>;

  // Like `makeStore` but relies on the caller to both introspect on a
  // (potentially) serialized object and produce a T from it or return a
  // default value.
  //
  // Note: it's strongly preferred to use makeStore as it's much simpler
  // and less error prone. This function is only for advanced users who
  // actually want to handle forward/back-compat.
  makeStoreWithMigrate<T>(migrateFn: (ser: unknown | undefined) => T): Store<T>;
}
