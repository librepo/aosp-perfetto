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

import {fromNs, timeToCode} from '../common/time';
import {copyToClipboard} from './clipboard';
import {menuItem} from './popup_menu';
import {toTraceTime, TPTimestamp} from './sql_types';
import {value, Value} from './value';

// This file contains helpers for creating `Value`s for well-known types.

export function num(n: number): Value;
export function num(n?: number): Value|null;
export function num(n?: number): Value|null {
  if (n === undefined) {
    return null;
  }
  return value(`${n}`);
}

export function bool(b: boolean): Value;
export function bool(b?: boolean): Value|null;
export function bool(b?: boolean): Value|null {
  if (b === undefined) {
    return null;
  }
  return value(b ? 'true' : 'false');
}

export function timestamp(ts: TPTimestamp): Value;
export function timestamp(ts?: TPTimestamp): Value|null;
export function timestamp(ts?: TPTimestamp): Value|null {
  if (ts === undefined) {
    return null;
  }
  return value(timeToCode(toTraceTime(ts)));
}

export function duration(dur: number): Value;
export function duration(dur?: number): Value|null;
export function duration(dur?: number): Value|null {
  if (dur === undefined) {
    return null;
  }
  return value(timeToCode(fromNs(dur)));
}

export function sqlReference(tableName: string, id: number): Value {
  return value(`${tableName}[${id}]`, {
    contextMenu: [
      menuItem(
          'Copy SQL query',
          () => {
            copyToClipboard(`select * from ${tableName} where id=${id}`);
          },
          ),
    ],
  });
}
