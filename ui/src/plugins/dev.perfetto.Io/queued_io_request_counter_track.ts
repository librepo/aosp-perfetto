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

import m from 'mithril';
import {Icons} from '../../base/semantic_icons';
import {
  BaseCounterTrack,
  CounterOptions,
} from '../../frontend/base_counter_track';
import {TrackContext} from '../../public/track';
import {Button} from '../../widgets/button';
import {Trace} from '../../public/trace';

export class QueuedIoRequestCounterTrack extends BaseCounterTrack {
  private device: number;

  constructor(ctx: TrackContext, trace: Trace, device: number) {
    super({
      trace,
      uri: ctx.trackUri,
    });
    this.device = device;
  }

  getTrackShellButtons(): m.Children {
    return m(Button, {
      onclick: () => {
        this.trace.workspace.findTrackByUri(this.uri)?.remove();
      },
      icon: Icons.Close,
      title: 'Close',
      compact: true,
    });
  }

  protected getDefaultCounterOptions(): CounterOptions {
    const options = super.getDefaultCounterOptions();
    options.yRangeRounding = 'strict';
    options.yRange = 'viewport';
    return options;
  }

  getSqlSource() {
    return `
      SELECT ts, req_in_queue_or_device as value
      FROM slice_block_io_requests_in_queue_or_device
      WHERE dev = ${String(this.device)}
    `;
  }
}
