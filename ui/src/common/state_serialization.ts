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

import {globals} from '../frontend/globals';
import {isString} from '../base/object_utils';
import {assertExists} from '../base/logging';
import {time} from '../base/time';

import {
  arrayOf,
  num,
  optStr,
  record,
  requiredStr,
  runValidator,
  ValidatedType,
  ValidationError,
} from '../base/validators';

// This is the subset of the state that gets de/serialized.

const serializedTime = requiredStr;

const serializedState = record({
  version: num(0),
  traceUuid: requiredStr,
  pinnedTracks: arrayOf(requiredStr),
  viewport: record({
    start: serializedTime,
    end: serializedTime,
  }),
  notes: arrayOf(record({
    id: requiredStr,
    start: requiredStr,
    end: optStr,
    color: requiredStr,
    text: requiredStr,
  })),
  // For now we only support single selection.
  selection: arrayOf(record({
    trackKey: requiredStr,
    eventId: requiredStr,
  })),
  plugins: arrayOf(record({
    id: requiredStr,
    store: requiredStr, // TODO here lax validator
  })),
});

type SerializedState = ValidatedType<typeof serializedState>;
type SerializedNote = ValidatedType<typeof serializedState.validators.notes.elementValidator>;
type SerializedSelection = ValidatedType<typeof serializedState.validators.selection.elementValidator>;


export const STATE_VERSION = 58;

export function serializeAppState(): string {
  const vizState = globals.state.frontendLocalState.visibleState;

  const notes : SerializedNote[] = [];
  for (const [id, note] of Object.entries(globals.state.notes)) {
    if (note.noteType === 'DEFAULT') {
      notes.push({
        id,
        start: serializeBigInt(note.timestamp),
        color: note.color,
        text: note.text,
      } as SerializedNote);
    } else if (note.noteType === 'AREA') {
      const area = globals.state.areas[note.areaId];
      if (area === undefined) continue;
      notes.push({
        id,
        start: serializeBigInt(area.start),
        end: serializeBigInt(area.end),
        color: note.color,
        text: note.text,
      } as SerializedNote);
    }
  }

  // TODO(primiano): support serialization of other selection types.
  const selection : SerializedSelection[] = [];
  if (globals.state.selection.kind === 'single') {
    selection.push({
      eventId: globals.state.selection.eventId,
      trackKey: globals.state.selection.trackKey,
    });
  }

  const state : SerializedState = {
    version: STATE_VERSION,
    traceUuid: assertExists(globals.state.traceUuid),
    pinnedTracks: globals.state.pinnedTracks,
    viewport: {
      start: serializeBigInt(vizState.start),
      end: serializeBigInt(vizState.end),
    },
    notes,

  };


  // const appState = globals.state;
  // let traceFile : ArrayBuffer | undefined = undefined;
  // let traceName = `trace.pftrace`; // TODO dns

  // if (args.traceFile === 'EXTRACT_FOR_UPLOAD') {
  //   const engine = assertExists(globals.getCurrentEngine());
  //   if (engine.source.type === 'FILE') {
  //     traceFile = engine.source.file.arrayBuffer;
  //     traceName = engine.source.file.name;
  //   } else if (engine.source.type === 'ARRAY_BUFFER') {
  //     traceFile = engine.source.buffer;
  //     traceName = engine.source.fileName ?? traceName;
  //   } else if (engine.source.type !== 'URL') {
  //     throw new Error(`Cannot share trace ${JSON.stringify(engine.source)}`);
  //   }
  // }

  // Create a copy of the state that doesn't contain the
  uploadState = produce(globals.state, (draft) => {
    assertExists(draft.engine).source = {type: 'URL', url};
  });

  return serializeStateObject(globals.state);
}

function serializeBigInt(v: bigint) {
  return v.toString();
}

// Bigint's are not serializable using JSON.stringify, so we use a special
// object when serialising
type SerializedBigint = {
  __kind: 'bigint';
  value: string;
};

// Check if a value looks like a serialized bigint
function isSerializedBigint(value: unknown): value is SerializedBigint {
  if (value === null) {
    return false;
  }
  if (typeof value !== 'object') {
    return false;
  }
  if ('__kind' in value && 'value' in value) {
    return value.__kind === 'bigint' && isString(value.value);
  }
  return false;
}

function serializeStateObject(object: unknown): string {
  const json = JSON.stringify(object, (key, value) => {
    if (typeof value === 'bigint') {
      return {
        __kind: 'bigint',
        value: value.toString(),
      };
    }
    return key === 'nonSerializableState' ? undefined : value;
  });
  return json;
}

function deserializeStateObject<T>(json: string): T {
  const object = JSON.parse(json, (_key, value) => {
    if (isSerializedBigint(value)) {
      return BigInt(value.value);
    }
    return value;
  });
  return object as T;
}
