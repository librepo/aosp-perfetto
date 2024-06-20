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
import {
  arrayOf,
  num,
  optStr,
  record,
  requiredNum,
  requiredStr,
  runValidator,
  ValidatedType,
} from '../base/validators';
import {HighPrecisionTimeSpan} from './high_precision_time';
import {Time} from '../base/time';

// TODO update this comment as this deals only with App state not permalink.
// There are two different use cases here
// 1. Uploading the current trace in a Cloud Storage (GCS) file AND serializing
//    the app state into a different GCS JSON file. This is what happens when
//    clicking on "share trace" on a local file manually opened.
// 2. [future use case] Uploading the current state in a GCS JSON file, but
//    letting the trace file come from a deep-link via postMessage().
//    This is the case when traces are opened via Dashboards (e.g. APC) and we
//    want to persist only the state itself, not the trace file.
//
// In order to do so, we define two concepts
// 1. Serialization of the app state:
//    This is a JSON object that represents the visual app state (pinned tracks,
//    visible viewport bounds, etc) BUT not the trace source.
// 2. An outer layer that contains 1 AND a link to the trace file.
//
// In a nutshell:
//   AppState:  {viewport: {...}, pinnedTracks: {...}, notes: {...}}
//   Permalink: {appState: {see above}, traceUrl: 'https://gcs/trace/file'}

const serializedTime = requiredStr;

const appStateValidator = record({
  version: num(0),
  pinnedTracks: arrayOf(requiredStr),
  viewport: record({
    start: serializedTime,
    end: serializedTime,
  }),
  notes: arrayOf(
    record({
      id: requiredStr,
      start: requiredStr,
      end: optStr,
      color: requiredStr,
      text: requiredStr,
    }),
  ),
  // For now we only support single selection.
  selection: arrayOf(
    record({
      trackKey: requiredStr,
      eventId: requiredNum,
    }),
  ),
  plugins: arrayOf(
    record({
      id: requiredStr,
      store: requiredStr, // TODO here lax validator
    }),
  ),
});

type SerializedState = ValidatedType<typeof appStateValidator>;
type SerializedNote = ValidatedType<
  typeof appStateValidator.validators.notes.elementValidator
>;
type SerializedSelection = ValidatedType<
  typeof appStateValidator.validators.selection.elementValidator
>;

export const STATE_VERSION = 58;

export function serializeAppState(): SerializedState {
  const vizState = globals.state.frontendLocalState.visibleState;

  const notes: SerializedNote[] = [];
  for (const [id, note] of Object.entries(globals.state.notes)) {
    if (note.noteType === 'DEFAULT') {
      notes.push({
        id,
        start: serializeBigInt(note.timestamp),
        color: note.color,
        text: note.text,
      } as SerializedNote);
    } else if (note.noteType === 'SPAN') {
      notes.push({
        id,
        start: serializeBigInt(note.start),
        end: serializeBigInt(note.end),
        color: note.color,
        text: note.text,
      } as SerializedNote);
    }
  }

  // TODO(primiano): support serialization of other selection types.
  const selection: SerializedSelection[] = [];
  if (globals.state.selection.kind === 'single') {
    selection.push({
      eventId: globals.state.selection.eventId,
      trackKey: globals.state.selection.trackKey,
    });
  }

  const state: SerializedState = {
    version: STATE_VERSION,
    pinnedTracks: globals.state.pinnedTracks,
    viewport: {
      start: serializeBigInt(vizState.start),
      end: serializeBigInt(vizState.end),
    },
    notes,
    selection,
    plugins: [], // TODO here DNS
  };

  return state;
}

/**
 * This function gets invoked after the trace is loaded, but before plugins,
 * track decider and initial selections are made.
 * @param appState the JSON-decoded app state object.
 */
export function deserializeAppStatePhase1(appState: unknown): void {
  const _serState = runValidator(appStateValidator, appState).result;
  console.assert(_serState);
  // TODO restore plugins store here.
}

/**
 * This function gets invoked after the trace controller has run and all plugins
 * have executed.
 * @param appState the JSON-decoded app state object.
 */
export function deserializeAppStatePhase2(appState: unknown): void {
  const serState = runValidator(appStateValidator, appState).result;
  globals.timeline.updateVisibleTime(
    new HighPrecisionTimeSpan(
      Time.fromRaw(BigInt(serState.viewport.start)),
      Time.fromRaw(BigInt(serState.viewport.end)),
    ),
  );
  globals.store.edit((draft) => {
    // Restore the pinned tracks, if they exist.
    const tracksToPin : string[] = [];
    for (const trackKey of serState.pinnedTracks) {
      if (trackKey in globals.state.tracks) {
        tracksToPin.push(trackKey);
      }
    }
    draft.pinnedTracks = tracksToPin;
  });
}

function serializeBigInt(v: bigint) {
  return v.toString();
}

// // Bigint's are not serializable using JSON.stringify, so we use a special
// // object when serialising
// type SerializedBigint = {globals.store.edit
//   }
//   if (typeof value !== 'object') {
//     return false;
//   }
//   if ('__kind' in value && 'value' in value) {
//     return value.__kind === 'bigint' && isString(value.value);
//   }
//   return false;
// }

// function serializeStateObject(object: unknown): string {
//   const json = JSON.stringify(object, (key, value) => {
//     if (typeof value === 'bigint') {
//       return {
//         __kind: 'bigint',
//         value: value.toString(),
//       };
//     }
//     return key === 'nonSerializableState' ? undefined : value;
//   });
//   return json;
// }

// function deserializeStateObject<T>(json: string): T {
//   const object = JSON.parse(json, (_key, value) => {
//     if (isSerializedBigint(value)) {
//       return BigInt(value.value);
//     }
//     return value;
//   });
//   return object as T;
// }
