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

import {assertExists, assertTrue, assertUnreachable} from '../base/logging';
import {
  Selection,
  LegacySelection,
  Area,
  ProfileType,
  SelectionOpts,
  SelectionManager,
} from '../public/selection';
import {duration, Time, time, TimeSpan} from '../base/time';
import {
  GenericSliceDetailsTabConfig,
  GenericSliceDetailsTabConfigBase,
} from '../public/details_panel';
import {raf} from './raf_scheduler';
import {exists, Optional} from '../base/utils';
import {TrackManagerImpl} from './track_manager';
import {SearchResult} from '../public/search';
import {SelectionResolver} from './selection_resolver';
import {Engine} from '../trace_processor/engine';
import {ScrollHelper} from './scroll_helper';
import {NoteManagerImpl} from './note_manager';

const INSTANT_FOCUS_DURATION = 1n;
const INCOMPLETE_SLICE_DURATION = 30_000n;

// There are two selection-related states in this class.
// 1. _selection: This is the "input" / locator of the selection, what other
//    parts of the codebase specify (e.g., a tuple of trackUri + eventId) to say
//    "please select this object if it exists".
// 2. _selected{Slice,ThreadState}: This is the resolved selection, that is, the
//    rich details about the object that has been selected. If the input
//    `_selection` is valid, this is filled in the near future. Doing so
//    requires querying the SQL engine, which is an async operation.
export class SelectionManagerImpl implements SelectionManager {
  private _selection: Selection = {kind: 'empty'};
  private _selectedSlice?: SelectedSliceDetails;
  private _selectedThreadState?: SelectedThreadStateDetails;
  private _selectionResolver?: SelectionResolver;
  private _pendingScrollId?: number;

  // TODO(primiano): all the injected dependencies below should become mandatory
  // once we get rid of globals.
  constructor(
    private _deps?: {
      engine: Engine;
      trackManager: TrackManagerImpl;
      noteManager: NoteManagerImpl;
      scrollHelper: ScrollHelper;
      onSelectionChange: (s: Selection, opts: SelectionOpts) => void;
    },
  ) {
    if (_deps !== undefined) {
      this._selectionResolver = new SelectionResolver(
        _deps.engine,
        _deps.trackManager,
      );
      _deps.noteManager.onNoteDeleted = (noteId) => {
        if (this.selection.kind === 'note' && this.selection.id === noteId) {
          this.clear();
        }
      };
    }
  }

  clear(): void {
    this.setSelection({kind: 'empty'});
  }

  setEvent(trackUri: string, eventId: number) {
    this.setSelection({
      kind: 'single',
      trackUri,
      eventId,
    });
  }

  setNote(args: {id: string}) {
    this.setSelection({
      kind: 'note',
      id: args.id,
    });
  }

  setArea(args: Area): void {
    const {start, end} = args;
    assertTrue(start <= end);
    this.setSelection({
      kind: 'area',
      ...args,
    });
  }

  toggleTrackAreaSelection(trackUri: string) {
    const curSelection = this._selection;
    if (curSelection.kind !== 'area') return;

    let trackUris = curSelection.trackUris.slice();
    if (!trackUris.includes(trackUri)) {
      trackUris.push(trackUri);
    } else {
      trackUris = trackUris.filter((t) => t !== trackUri);
    }
    this.setSelection({
      ...curSelection,
      trackUris,
    });
  }

  toggleGroupAreaSelection(trackUris: string[]) {
    const curSelection = this._selection;
    if (curSelection.kind !== 'area') return;

    const allTracksSelected = trackUris.every((t) =>
      curSelection.trackUris.includes(t),
    );

    let newTrackUris: string[];
    if (allTracksSelected) {
      // Deselect all tracks in the list
      newTrackUris = curSelection.trackUris.filter(
        (t) => !trackUris.includes(t),
      );
    } else {
      newTrackUris = curSelection.trackUris.slice();
      trackUris.forEach((t) => {
        if (!newTrackUris.includes(t)) {
          newTrackUris.push(t);
        }
      });
    }
    this.setSelection({
      ...curSelection,
      trackUris: newTrackUris,
    });
  }

  // There is no matching addLegacy as we did not support multi-single
  // selection with the legacy selection system.
  setLegacy(legacySelection: LegacySelection, opts?: SelectionOpts): void {
    this.setSelection(
      {
        kind: 'legacy',
        legacySelection,
      },
      opts,
    );
  }

  setHeapProfile(args: {
    id: number;
    upid: number;
    ts: time;
    type: ProfileType;
  }): void {
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'HEAP_PROFILE',
        id: args.id,
        upid: args.upid,
        ts: args.ts,
        type: args.type,
      },
    });
  }

  setPerfSamples(args: {
    id: number;
    utid?: number;
    upid?: number;
    leftTs: time;
    rightTs: time;
    type: ProfileType;
  }) {
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'PERF_SAMPLES',
        id: args.id,
        utid: args.utid,
        upid: args.upid,
        leftTs: args.leftTs,
        rightTs: args.rightTs,
        type: args.type,
      },
    });
  }

  setCpuProfileSample(args: {id: number; utid: number; ts: time}): void {
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'CPU_PROFILE_SAMPLE',
        id: args.id,
        utid: args.utid,
        ts: args.ts,
      },
    });
  }

  setSchedSlice(args: {id: number; trackUri?: string}): void {
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'SCHED_SLICE',
        id: args.id,
        trackUri: args.trackUri,
      },
    });
  }

  setLegacySlice(
    args: {
      id: number;
      trackUri?: string;
      table?: string;
      scroll?: boolean;
    },
    opts?: SelectionOpts,
  ): void {
    this.setSelection(
      {
        kind: 'legacy',
        legacySelection: {
          kind: 'SLICE',
          id: args.id,
          table: args.table,
          trackUri: args.trackUri,
        },
      },
      opts,
    );
  }

  setGenericSlice(args: {
    id: number;
    sqlTableName: string;
    start: time;
    duration: duration;
    trackUri: string;
    detailsPanelConfig: {
      kind: string;
      config: GenericSliceDetailsTabConfigBase;
    };
  }): void {
    const detailsPanelConfig: GenericSliceDetailsTabConfig = {
      id: args.id,
      ...args.detailsPanelConfig.config,
    };
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'GENERIC_SLICE',
        id: args.id,
        sqlTableName: args.sqlTableName,
        start: args.start,
        duration: args.duration,
        trackUri: args.trackUri,
        detailsPanelConfig: {
          kind: args.detailsPanelConfig.kind,
          config: detailsPanelConfig,
        },
      },
    });
  }

  setThreadState(args: {id: number; trackUri?: string}): void {
    this.setSelection({
      kind: 'legacy',
      legacySelection: {
        kind: 'THREAD_STATE',
        id: args.id,
        trackUri: args.trackUri,
      },
    });
  }

  get selection(): Selection {
    return this._selection;
  }

  get legacySelection(): LegacySelection | null {
    return toLegacySelection(this._selection);
  }

  private setSelection(selection: Selection, opts?: SelectionOpts) {
    if (this._deps === undefined) return;
    this._selection = selection;
    this._pendingScrollId = opts?.pendingScrollId;
    this._deps.onSelectionChange(selection, opts ?? {});
    raf.scheduleFullRedraw();

    const legacySel = this.legacySelection;
    if (exists(legacySel)) {
      assertExists(this._selectionResolver)
        .resolveSelection(legacySel)
        .then((details?: SelectedSliceDetails) => {
          raf.scheduleFullRedraw();
          this._selectedSlice = undefined;
          this._selectedThreadState = undefined;
          if (this.legacySelection !== legacySel || details == undefined) {
            // The selection changed meanwhile.
            return;
          }
          if (legacySel.kind === 'THREAD_STATE') {
            this._selectedThreadState = details;
          } else {
            this._selectedSlice = details;
            if (exists(details.id) && details.id === this._pendingScrollId) {
              this._pendingScrollId = undefined;
              this.scrollToCurrentSelection();
            }
          }
        });
    }
  }

  selectSearchResult(searchResult: SearchResult) {
    if (this._deps === undefined) return;
    const {source, eventId, trackUri} = searchResult;
    if (eventId === undefined) {
      return;
    }
    switch (source) {
      case 'track':
        this._deps.scrollHelper.scrollTo({
          track: {uri: trackUri, expandGroup: true},
        });
        break;
      case 'cpu':
        this.setLegacy(
          {
            kind: 'SCHED_SLICE',
            id: eventId,
            trackUri,
          },
          {
            clearSearch: false,
            pendingScrollId: eventId,
            switchToCurrentSelectionTab: true,
          },
        );
        break;
      case 'log':
        this.setLegacy(
          {
            kind: 'LOG',
            id: eventId,
            trackUri,
          },
          {
            clearSearch: false,
            switchToCurrentSelectionTab: true,
          },
        );
        break;
      case 'slice':
        // Search results only include slices from the slice table for now.
        // When we include annotations we need to pass the correct table.
        this.setLegacy(
          {
            kind: 'SLICE',
            id: eventId,
            trackUri,
            table: 'slice',
          },
          {
            clearSearch: false,
            pendingScrollId: eventId,
            switchToCurrentSelectionTab: true,
          },
        );
        break;
      default:
        assertUnreachable(source);
    }
  }

  scrollToCurrentSelection() {
    const selection = this.legacySelection;
    if (!exists(selection)) return;
    const uri = selection.trackUri;
    this.findTimeRangeOfSelection().then((range) => {
      if (this._deps === undefined) return;
      this._deps.scrollHelper.scrollTo({
        time: range ? {...range} : undefined,
        track: uri ? {uri: uri, expandGroup: true} : undefined,
      });
    });
  }

  setSqlSlice(sliceId: number, sqlTrackId: number) {
    if (this._deps === undefined) return;
    const trackUri = this._deps.trackManager.findTrack((trackDescriptor) => {
      return trackDescriptor?.tags?.trackIds?.includes(sqlTrackId);
    })?.uri;
    this.setLegacy(
      {
        kind: 'SLICE',
        id: sliceId,
        trackUri,
        table: 'slice',
      },
      {
        pendingScrollId: sliceId,
      },
    );
  }

  async findTimeRangeOfSelection(): Promise<Optional<TimeSpan>> {
    if (this._deps === undefined) return undefined;
    const sel = this.selection;
    if (sel.kind === 'area') {
      return new TimeSpan(sel.start, sel.end);
    } else if (sel.kind === 'note') {
      const selectedNote = this._deps.noteManager.getNote(sel.id);
      if (selectedNote !== undefined) {
        const kind = selectedNote.noteType;
        switch (kind) {
          case 'SPAN':
            return new TimeSpan(selectedNote.start, selectedNote.end);
          case 'DEFAULT':
            return TimeSpan.fromTimeAndDuration(
              selectedNote.timestamp,
              INSTANT_FOCUS_DURATION,
            );
          default:
            assertUnreachable(kind);
        }
      }
    } else if (sel.kind === 'single') {
      const uri = sel.trackUri;
      const bounds = await this._deps.trackManager
        .getTrack(uri)
        ?.getEventBounds?.(sel.eventId);
      if (bounds) {
        return TimeSpan.fromTimeAndDuration(bounds.ts, bounds.dur);
      }
      return undefined;
    }

    const legacySel = this.legacySelection;
    if (!exists(legacySel)) {
      return undefined;
    }

    if (legacySel.kind === 'SCHED_SLICE' || legacySel.kind === 'SLICE') {
      return findTimeRangeOfSlice(this.selectedSlice ?? {});
    } else if (legacySel.kind === 'THREAD_STATE') {
      return findTimeRangeOfSlice(this._selectedThreadState ?? {});
    } else if (legacySel.kind === 'LOG') {
      // TODO(hjd): Make focus selection work for logs.
    } else if (legacySel.kind === 'GENERIC_SLICE') {
      return findTimeRangeOfSlice({
        ts: legacySel.start,
        dur: legacySel.duration,
      });
    }

    return undefined;
  }

  get selectedSlice(): Optional<SelectedSliceDetails> {
    return this._selectedSlice;
  }
}

function toLegacySelection(selection: Selection): LegacySelection | null {
  switch (selection.kind) {
    case 'area':
    case 'single':
    case 'empty':
    case 'note':
      return null;
    case 'union':
      for (const child of selection.selections) {
        const result = toLegacySelection(child);
        if (result !== null) {
          return result;
        }
      }
      return null;
    case 'legacy':
      return selection.legacySelection;
    default:
      assertUnreachable(selection);
      return null;
  }
}

// Returns the start and end points of a slice-like object If slice is instant
// or incomplete, dummy time will be returned which instead.
function findTimeRangeOfSlice(slice: {ts?: time; dur?: duration}): TimeSpan {
  if (exists(slice.ts) && exists(slice.dur)) {
    if (slice.dur === -1n) {
      return TimeSpan.fromTimeAndDuration(slice.ts, INCOMPLETE_SLICE_DURATION);
    } else if (slice.dur === 0n) {
      return TimeSpan.fromTimeAndDuration(slice.ts, INSTANT_FOCUS_DURATION);
    } else {
      return TimeSpan.fromTimeAndDuration(slice.ts, slice.dur);
    }
  } else {
    // TODO(primiano): unclear why we dont return undefined here.
    return new TimeSpan(Time.INVALID, Time.INVALID);
  }
}

export interface SelectedSliceDetails {
  ts?: time;
  absTime?: string;
  dur?: duration;
  threadTs?: time;
  threadDur?: duration;
  priority?: number;
  endState?: string | null;
  cpu?: number;
  id?: number;
  threadStateId?: number;
  utid?: number;
  wakeupTs?: time;
  wakerUtid?: number;
  wakerCpu?: number;
  category?: string;
  name?: string;
  tid?: number;
  threadName?: string;
  pid?: number;
  processName?: string;
  uid?: number;
  packageName?: string;
  versionCode?: number;
  description?: Map<string, string>;
}

export interface SelectedThreadStateDetails {
  ts?: time;
  dur?: duration;
}
