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

import {Actions} from '../common/actions';
import {randomColor} from '../common/colorizer';
import {fromNs, timeToCode} from '../common/time';

import {copyToClipboard} from './clipboard';
import {globals} from './globals';
import {menuItem} from './popup_menu';
import {toTraceTime, TPTimestamp} from './sql_types';
import {StringValue, value, Value} from './value';

// This file contains helpers for creating `Value`s for well-known types.

export function num(n: number): StringValue;
export function num(n?: number): StringValue|null;
export function num(n?: number): StringValue|null {
  if (n === undefined) {
    return null;
  }
  return value(`${n}`);
}

export function bool(b: boolean): StringValue;
export function bool(b?: boolean): StringValue|null;
export function bool(b?: boolean): StringValue|null {
  if (b === undefined) {
    return null;
  }
  return value(b ? 'true' : 'false');
}

export function timestamp(ts: TPTimestamp): StringValue;
export function timestamp(ts?: TPTimestamp): StringValue|null;
export function timestamp(ts?: TPTimestamp): StringValue|null {
  if (ts === undefined) {
    return null;
  }
  return value(timeToCode(toTraceTime(ts)), {
    nowrap: true,
    link: () => {
      globals.dispatch(Actions.addNote({
        timestamp: fromNs(ts),
        color: randomColor(),
        select: false,
      }));
    },
    onMouseOver: () => {
      globals.hover = {timestamp: fromNs(ts)};
    },
    onMouseOut: () => {
      globals.hover = undefined;
    },
  });
}

export function duration(dur: number, ts?: TPTimestamp): StringValue;
export function duration(dur?: number, ts?: TPTimestamp): StringValue|null;
export function duration(dur?: number, ts?: TPTimestamp): StringValue|null {
  if (dur === undefined) {
    return null;
  }
  const text = timeToCode(fromNs(dur));
  if (ts === undefined || dur === -1 || dur === 0) {
    return value(text);
  }
  return value(text, {
    link: () => {
      globals.dispatch(Actions.markArea({
        area: {
          startSec: fromNs(ts),
          endSec: fromNs(ts) + fromNs(dur),
          tracks: [],
        },
        persistent: false,
      }));
    },
    onMouseOver: () => {
      globals.hover = {timestamp: fromNs(ts), duration: fromNs(dur)};
    },
    onMouseOut: () => {
      globals.hover = undefined;
    },
  });
}

export function sqlReference(tableName: string, id: number): Value {
  return value(`${tableName}[${id}]`, {
    contextMenu: [
      menuItem(
          'Copy SQL query',
          () => {
            copyToClipboard(`select * from ${tableName} where id=${id}`);
          }),
    ],
  });
}
