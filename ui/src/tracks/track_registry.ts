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

import {assertFalse} from '../base/logging';
import {Engine} from '../common/engine';
import {Track} from '../frontend/track';
import {TrackInfo} from './track_types';


// The interface that each TrackFactory instance must implement.
export interface TrackFactory {
  listAvailableTracks(): Promise<TrackInfo[]>;
  createTrack(trackId: string, trackInfo: TrackInfo): Track;
}

// TODO maybe avoid split and make static methods?

// This interface is really just a type around the constructor required by
// the derived TrackFactory classes for the register() method (which takes a
// class, not an instance).
export interface TrackFactoryCtor {
  kind: string;
  new(engine: Engine): TrackFactory;
}


export class TrackRegistryV2 {
  // Maps kinds to TrackFactory classes (not instances).
  private static factoryCtors = new Map<string, TrackFactoryCtor>();

  // For the forEngine() method.
  private static instances = new WeakMap<Engine, TrackRegistryV2>();

  // Static methods. ---

  static register(trackFactoryCtor: TrackFactoryCtor) {
    // const engine = (window as {} as {engine: Engine}).engine; // TODO unhack.
    assertFalse(this.factoryCtors.has(trackFactoryCtor.kind));
    this.factoryCtors.set(trackFactoryCtor.kind, trackFactoryCtor);
  }

  static forEngine(engine: Engine) {
    let instance = this.instances.get(engine);
    if (instance === undefined) {
      instance = new TrackRegistryV2(engine, this.factoryCtors.values());
      this.instances.set(engine, instance);
    }
    return instance;
  }

  // Non-static methods. ---

  readonly engine: Engine;
  private nextTrackId = 0;

  // Maps kinds to TrackFactory instances (not classes).
  private factories = new Map<string, TrackFactory>();

  private constructor(
      engine: Engine, factoryCtors: Iterable<TrackFactoryCtor>) {
    this.engine = engine;
    for (const factoryCtor of factoryCtors) {
      this.factories.set(factoryCtor.kind, new factoryCtor(engine));
    }
  }

  async listAvailableTracks(): Promise<TrackInfo[]> {
    let tracks: TrackInfo[] = [];
    for (const factory of this.factories.values()) {
      tracks = tracks.concat(await factory.listAvailableTracks());
    }
    return tracks;
  }

  canHandleTrack(trackInfo: TrackInfo): boolean {
    return this.factories.has(trackInfo.kind);
  }

  createTrack(trackInfo: TrackInfo): Track|undefined {
    const factory = this.factories.get(trackInfo.kind);
    if (factory === undefined) return undefined;

    // TODO reason about this:
    // On one side I'd somehow like the track ids to be predictable/repeateable
    // (hence why this and not the UUID). On the other side, I wonder if we
    // remove and re-add a track, should it have the same id?
    // TODO this crashes when openign a 2nd trace. I think it's something about
    // tracks already having an id.
    const trackId = `${++this.nextTrackId}`;
    return factory.createTrack(trackId, trackInfo);
  }
}
