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

import {Brand} from '../../base/brand';

// Type-safe aliases for various flavours of ints Trace Processor exposes
// (e.g. timestamp or ids into a given SQL table) and functions to work with
// them.
//
// These rely on TypeScript's type branding: extending a number with additional
// compile-time-only type information, which prevents "implicit" conversions
// between different ids.

// Unique id for a process, id into |process| table.
export type Upid = bigint & {
  __type: 'Upid';
};

export function asUpid(v: bigint): Upid;
export function asUpid(v?: bigint): Upid | undefined;
export function asUpid(v?: bigint): Upid | undefined {
  return v as Upid | undefined;
}

// Unique id for a thread, id into |thread| table.
export type Utid = bigint & {
  __type: 'Utid';
};

export function asUtid(v: bigint): Utid;
export function asUtid(v?: bigint): Utid | undefined;
export function asUtid(v?: bigint): Utid | undefined {
  return v as Utid | undefined;
}

// Id into |slice| SQL table.
export type SliceSqlId = bigint & {
  __type: 'SliceSqlId';
};

export function asSliceSqlId(v: bigint): SliceSqlId;
export function asSliceSqlId(v?: bigint): SliceSqlId | undefined;
export function asSliceSqlId(v?: bigint): SliceSqlId | undefined {
  return v as SliceSqlId | undefined;
}

// Id into |sched| SQL table.
export type SchedSqlId = bigint & {
  __type: 'SchedSqlId';
};

export function asSchedSqlId(v: bigint): SchedSqlId;
export function asSchedSqlId(v?: bigint): SchedSqlId | undefined;
export function asSchedSqlId(v?: bigint): SchedSqlId | undefined {
  return v as SchedSqlId | undefined;
}

// Id into |thread_state| SQL table.
export type ThreadStateSqlId = bigint & {
  __type: 'ThreadStateSqlId';
};

export function asThreadStateSqlId(v: bigint): ThreadStateSqlId;
export function asThreadStateSqlId(v?: bigint): ThreadStateSqlId | undefined;
export function asThreadStateSqlId(v?: bigint): ThreadStateSqlId | undefined {
  return v as ThreadStateSqlId | undefined;
}

export type ArgSetId = Brand<bigint, 'ArgSetId'>;

export function asArgSetId(v: bigint): ArgSetId;
export function asArgSetId(v?: bigint): ArgSetId | undefined;
export function asArgSetId(v?: bigint): ArgSetId | undefined {
  return v as ArgSetId | undefined;
}

// Id into |args| SQL table.
export type ArgsId = Brand<bigint, 'ArgsId'>;

export function asArgId(v: bigint): ArgsId;
export function asArgId(v?: bigint): ArgsId | undefined;
export function asArgId(v?: bigint): ArgsId | undefined {
  return v as ArgsId | undefined;
}
