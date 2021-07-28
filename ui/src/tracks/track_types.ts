// Copyright (C) 2021 The Android Open Source Project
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

// This file contains common types used in several places. It is mainly intended
// to avoid import cycles.
// Avoid any imports in this file.

export const SCROLLING_TRACK_GROUP = 'ScrollingTracks';

export enum TrackKindPriority {
  'MAIN_THREAD' = 0,
  'RENDER_THREAD' = 1,
  'GPU_COMPLETION' = 2,
  'ORDINARY' = 3
}

// TODO maybe this should be elsewhere.
export type Serializable = string|number|boolean|null|undefined|Serializable[]|
    {[key: string]: Serializable};

export interface TrackConfig {
  [key: string]: Serializable;
}

// This interface is used mainly in 3 places:
// A: When a TrackFactory listAvailableTracks(), it returns a list of TrackInfo
//    for each track that can be instantiated (no track is created here).
// B: When trace_controller decides to instantiate tracks from the above (well,
//    today all available tracks are instantiated, but in future will change),
//    the TrackInfo object is passed back to the createTrack() method to tell
//    the factory which of the many tracks (e.g., for which CPU) it wants to
//    instantiate.
// C: This is also the object retained in the globals.state.tracks[ID] which
//    contains the mutable state of a track.
// An argument can be made to have different object for C vs (A,B) but so far
// there doesn't seem to be a strong need to differenciate them.
// All fields here must be of plain type (For state serialization).
// TODO maybe rename to TrackConfig?
export interface TrackInfo {
  // TODO should this have an id? Or should the ID just be in the key of
  // state.tracks? Can't tell.

  // The ID of the the trace processor instance this track was loaded from.
  engineId: string;

  // This is the |id| column of the |track| table which generated this (UI)
  // track. This is set in most track implementation. A notable exception is
  // CpuSliceTrack (from the |sched| table) which is special and doesn't have
  // a matching track for perf/memory reasons (instead uses the |cpu| column).
  sqlTrackId ?: number;

  // The name of the track, as will be displayed in the UI. This should be
  // unique per track instance (for the benefit of the user).
  name: string;

  // This matches the |kind| of the TrackFactory object that created the track.
  // All tracks created by the same factory (e.g. all N CpuSliceTrack instances)
  // have the same kind.
  kind: string;

  trackKindPriority: TrackKindPriority;
  trackGroup?: string;

  // The TrackFactory can extend this with fields that will be used when
  // creating instances of the track (e.g. the cpu index for CPU tracks).
  // TODO this should really be TrackConfig, not {}. But this requires that all
  // the XXXConfig do "extends TrackConfigs". Skipping for now, will fix later.
  config: {};  // TrackConfig;
}
