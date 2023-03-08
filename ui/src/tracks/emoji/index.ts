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

import {Actions} from '../../common/actions';
import {PluginContext} from '../../common/plugin_api';
import {TrackData} from '../../common/track_data';
import {TrackButton, TrackButtonAttrs} from '../../frontend/track_panel';
import {globals} from '../../frontend/globals';
import {NewTrackArgs, Track} from '../../frontend/track';
import {Event, ConcreteEventSet, EventSet} from '../../common/event_set';
import {
  EngineProxy,
  TrackInfo,
} from '../../common/plugin_api';
import * as m from 'mithril';
import {toNs, fromNs} from '../../common/time';

export const EMOJI_TRACK_KIND = 'EmojiTrack';

export interface Config {
  emoji: Event[],
}

export interface Data extends TrackData {
}

export class EmojiTrack extends Track<Config, Data> {
  static readonly kind: string = EMOJI_TRACK_KIND;
  static create(args: NewTrackArgs): Track {
    return new EmojiTrack(args);
  }

  constructor(args: NewTrackArgs) {
    super(args);
    this.frontendOnly = true;
  }

  renderCanvas(ctx: CanvasRenderingContext2D): void {
    const {timeScale} = globals.frontendLocalState;
    ctx.textAlign = 'center';
    ctx.font = '24px serif';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = 'black';
    for (const e of this.config.emoji) {
      const x = timeScale.timeToPx(fromNs(e.ts as number));
      ctx.fillText(`${e.emoji}`, x, this.getHeight()/2);
    }
  }

  getHeight() {
    return 28;
  }

  getTrackShellButtons(): Array<m.Vnode<TrackButtonAttrs>> {
    return [m(TrackButton, {
      action: () => {
        const config = Object.assign({}, this.config);
        config.emoji.push(randomEmoji());
        globals.dispatch(Actions.updateTrackConfig({
          id: this.trackId,
          config,
        }));
      },
      i: 'add_reaction',
      tooltip: 'Add Emoji',
      showButton: true,
    })];
  }

  get events(): EventSet {
    return ConcreteEventSet.create(this.config.emoji);
  }
}

const EMOJI = [
  '😜',
  '😂',
  '😍',
  '😻',
  '🏳️‍🌈',
  '🌈',
  '🧑‍🎤',
];

let nextId = 0;
function randomEmoji(): Event {
  const {visibleWindowTime} = globals.frontendLocalState;
  const span = visibleWindowTime;
  const tsS = Math.random() * (span.end - span.start) + span.start;
  const ts = toNs(tsS);
  return {
    id: `emoji-${nextId++}`,
    emoji: EMOJI[Math.floor(Math.random() * EMOJI.length)],
    ts,
  };
}

async function trackProvider(_engine: EngineProxy): Promise<TrackInfo[]> {
  const track = {
      trackKind: EMOJI_TRACK_KIND,
      name: 'Emoji',
      config: {
        emoji: [],
      },
  };
  return [track];
}

function activate(ctx: PluginContext) {
  ctx.registerTrack(EmojiTrack);
  ctx.registerTrackProvider(trackProvider);
}

export const plugin = {
  pluginId: 'perfetto.Emoji',
  activate,
};

