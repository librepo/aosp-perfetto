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
import {HighPrecisionTimeSpan} from './high_precision_time';
import {Time} from '../base/time';
import {z} from 'zod';

// When it comes to serialization & permalinks there are two different use cases
// 1. Uploading the current trace in a Cloud Storage (GCS) file AND serializing
//    the app state into a different GCS JSON file. This is what happens when
//    clicking on "share trace" on a local file manually opened.
// 2. [future use case] Uploading the current state in a GCS JSON file, but
//    letting the trace file come from a deep-link via postMessage().
//    This is the case when traces are opened via Dashboards (e.g. APC) and we
//    want to persist only the state itself, not the trace file.
//
// In order to do so, we have two layers of serialization
// 1. Serialization of the app state (This file):
//    This is a JSON object that represents the visual app state (pinned tracks,
//    visible viewport bounds, etc) BUT not the trace source.
// 2. An outer layer that contains the app state AND a link to the trace file.
//    (permalink.ts)
//
// In a nutshell:
//   AppState:  {viewport: {...}, pinnedTracks: {...}, notes: {...}}
//   Permalink: {appState: {see above}, traceUrl: 'https://gcs/trace/file'}
//
// This file deals with the app state. permalink.ts deals with the outer layer.

const selectionSchema = z.discriminatedUnion('kind', [
  z.object({
    kind: z.literal('TRACK_EVENT'),
    trackKey: z.string(),
    eventId: z.string(),
  }),
  z.object({kind: z.literal('LEGACY_SLICE'), id: z.number()}),
  z.object({kind: z.literal('LEGACY_SCHED_SLICE'), id: z.number()}),
  z.object({kind: z.literal('LEGACY_THREAD_STATE'), id: z.number()}),
]);

const noteSchema = z
  .object({
    id: z.string(),
    start: z.string(),
    color: z.string(),
    text: z.string(),
  })
  .and(
    z.discriminatedUnion('noteType', [
      z.object({noteType: z.literal('DEFAULT')}),
      z.object({noteType: z.literal('SPAN'), end: z.string()}),
    ]),
  );

const pluginSchema = z.object({
  id: z.string(),
  state: z.any(),
});

const schema = z
  .object({
    pinnedTracks: z.array(z.string()),
    viewport: z.object({
      start: z.string(),
      end: z.string(),
    }),
    selection: z.array(selectionSchema),
    notes: z.array(noteSchema),
    plugins: z.array(pluginSchema),
  })
  .partial();

export type SerializedState = z.infer<typeof schema>;

export function serializeAppState(): SerializedState {
  const vizState = globals.state.frontendLocalState.visibleState;

  const notes = new Array<z.infer<typeof noteSchema>>();
  for (const [id, note] of Object.entries(globals.state.notes)) {
    if (note.noteType === 'DEFAULT') {
      notes.push({
        noteType: 'DEFAULT',
        id,
        start: bigIntToStr(note.timestamp),
        color: note.color,
        text: note.text,
      });
    } else if (note.noteType === 'SPAN') {
      notes.push({
        noteType: 'SPAN',
        id,
        start: bigIntToStr(note.start),
        end: bigIntToStr(note.end),
        color: note.color,
        text: note.text,
      });
    }
  }

  const selection = new Array<z.infer<typeof selectionSchema>>();
  const stateSel = globals.state.selection;
  if (stateSel.kind === 'single') {
    selection.push({
      kind: 'TRACK_EVENT',
      trackKey: stateSel.trackKey,
      eventId: stateSel.eventId.toString(),
    });
  } else if (stateSel.kind === 'legacy') {
    // TODO(primiano): get rid of these once we unify selection.
    switch (stateSel.legacySelection.kind) {
      case 'SLICE':
        selection.push({
          kind: 'LEGACY_SLICE',
          id: stateSel.legacySelection.id,
        });
        break;
      case 'SCHED_SLICE':
        selection.push({
          kind: 'LEGACY_SCHED_SLICE',
          id: stateSel.legacySelection.id,
        });
        break;
      case 'THREAD_STATE':
        selection.push({
          kind: 'LEGACY_THREAD_STATE',
          id: stateSel.legacySelection.id,
        });
        break;
    }
  }

  const plugins = new Array<z.infer<typeof pluginSchema>>();
  for (const [id, pluginState] of Object.entries(globals.state.plugins)) {
    plugins.push({id, state: pluginState});
  }

  return {
    pinnedTracks: globals.state.pinnedTracks,
    viewport: {
      start: bigIntToStr(vizState.start),
      end: bigIntToStr(vizState.end),
    },
    notes,
    selection,
    plugins,
  };
}

/**
 * Checks whether the schema validator could parse the appState or some
 * incompatible change was detected.
 * @param appState the JSON-decoded object.
 * @returns true if the schema validator was successful, false otherwise.
 */
export function isSerializedAppStateValid(appState: unknown): boolean {
  const tryParse = schema.safeParse(appState);
  if (tryParse.error) {
    console.log('Failed to parse permalink state', tryParse.error);
  }
  return tryParse.success;
}

/**
 * This function gets invoked after the trace is loaded, but before plugins,
 * track decider and initial selections are run.
 * @param appState the JSON-decoded app state object.
 */
export function deserializeAppStatePhase1(appState: unknown): void {
  const parsedState = schema.parse(appState);
  // Restore the plugin state.
  globals.store.edit((draft) => {
    for (const p of parsedState.plugins ?? []) {
      draft.plugins[p.id] = p.state ?? {};
    }
  });
}

/**
 * This function gets invoked after the trace controller has run and all plugins
 * have executed.
 * @param appState the JSON-decoded app state object.
 */
export function deserializeAppStatePhase2(appState: unknown): void {
  const parsedState = schema.parse(appState);
  if (parsedState.viewport !== undefined) {
    globals.timeline.updateVisibleTime(
      new HighPrecisionTimeSpan(
        Time.fromRaw(BigInt(parsedState.viewport.start)),
        Time.fromRaw(BigInt(parsedState.viewport.end)),
      ),
    );
  }
  globals.store.edit((draft) => {
    // Restore the pinned tracks, if they exist.
    const tracksToPin: string[] = [];
    for (const trackKey of parsedState.pinnedTracks ?? []) {
      if (trackKey in globals.state.tracks) {
        tracksToPin.push(trackKey);
      }
    }
    draft.pinnedTracks = tracksToPin;

    // Restore notes
    for (const note of parsedState.notes ?? []) {
      const commonArgs = {
        id: note.id,
        timestamp: Time.fromRaw(BigInt(note.start)),
        color: note.color,
        text: note.text,
      };
      if (note.noteType === 'DEFAULT') {
        draft.notes[note.id] = {
          noteType: 'DEFAULT',
          ...commonArgs,
        };
      } else if (note.noteType === 'SPAN') {
        draft.notes[note.id] = {
          noteType: 'SPAN',
          start: commonArgs.timestamp,
          end: Time.fromRaw(BigInt(note.end)),
          ...commonArgs,
        };
      }
    }

    // Restore the selection
    const sel = (parsedState.selection ?? [])[0];
    if (sel !== undefined) {
      switch (sel.kind) {
        case 'TRACK_EVENT':
          draft.selection = {
            kind: 'single',
            trackKey: sel.trackKey,
            eventId: parseInt(sel.eventId),
          };
          break;
        case 'LEGACY_SCHED_SLICE':
          draft.selection = {
            kind: 'legacy',
            legacySelection: {kind: 'SCHED_SLICE', id: sel.id},
          };
          break;
        case 'LEGACY_SLICE':
          draft.selection = {
            kind: 'legacy',
            legacySelection: {kind: 'SLICE', id: sel.id},
          };
          break;
        case 'LEGACY_THREAD_STATE':
          draft.selection = {
            kind: 'legacy',
            legacySelection: {kind: 'THREAD_STATE', id: sel.id},
          };
          break;
      }
    }
  });
}

function bigIntToStr(v: bigint) {
  return v.toString();
}
