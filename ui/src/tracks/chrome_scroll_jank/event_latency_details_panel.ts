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

import m from 'mithril';

import {exists} from '../../base/utils';
import {raf} from '../../core/raf_scheduler';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {renderArguments} from '../../frontend/slice_args';
import {renderDetails} from '../../frontend/slice_details';
import {getSlice, SliceDetails, sliceRef} from '../../frontend/sql/slice';
import {asSliceSqlId} from '../../frontend/sql_types';
import {NUM, STR} from '../../trace_processor/query_result';
import {DetailsShell} from '../../widgets/details_shell';
import {GridLayout, GridLayoutColumn} from '../../widgets/grid_layout';
import {Section} from '../../widgets/section';
import {MultiParagraphText, TextParagraph} from '../../widgets/text_paragraph';
import {Tree, TreeNode} from '../../widgets/tree';

import {JANKY_LATENCY_NAME} from './event_latency_track';
import {
  buildWidgetForScrollJankCauses,
  getScrollJankCauseStage,
} from './scroll_jank_cause_link_utils';
import {ScrollJankCauseMap} from './scroll_jank_cause_map';
import {
  getScrollJankSlices,
  getSliceForTrack,
  ScrollJankSlice,
} from './scroll_jank_slice';
import {ScrollJankV3Track} from './scroll_jank_v3_track';

const EVENT_LATENCY_SLICE_NAME = 'EventLatency';

export class EventLatencySliceDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'dev.perfetto.EventLatencySliceDetailsPanel';

  private loaded = false;
  private name = '';

  private sliceDetails?: SliceDetails;
  private jankySlice?: ScrollJankSlice;

  private causeWidget?: m.Child;

  static create(args: NewBottomTabArgs): EventLatencySliceDetailsPanel {
    return new EventLatencySliceDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.loadData();
  }

  async loadData() {
    const queryResult = await this.engine.query(`
      SELECT
        name
      FROM ${this.config.sqlTableName}
      WHERE id = ${this.config.id}
      `);

    const iter = queryResult.firstRow({
      name: STR,
    });

    this.name = iter.name;

    await this.loadSlice();
    await this.loadJankDetails();
    this.loaded = true;
  }

  async loadSlice() {
    this.sliceDetails =
        await getSlice(this.engine, asSliceSqlId(this.config.id));
    raf.scheduleRedraw();
  }

  // Slices for the EventLatency track may include top-level EventLatency, and
  // sub-stages (descendants). They may also include EventLatencies where jank
  // did not occur. If jank occurred during a specific EventLatency, we want to
  // be able to jump to the jank interval, or cause processes/threads easily,
  // from any EventLatency/descendant slice.
  async loadJankDetails() {
    if (exists(this.sliceDetails)) {
      // Get the id for the top-level EventLatency slice (this or parent), as
      // this id is used in the ScrollJankV3 track to identify the corresponding
      // janky interval.
      let eventLatencyId = -1;
      if (this.sliceDetails.name == EVENT_LATENCY_SLICE_NAME) {
        eventLatencyId = this.sliceDetails.id;
      } else {
        const queryResult = await this.engine.query(`
          SELECT
            id
          FROM ancestor_slice(${this.sliceDetails.id})
          WHERE name = '${EVENT_LATENCY_SLICE_NAME}'
        `);
        const it = queryResult.iter({
          id: NUM,
        });
        for (; it.valid(); it.next()) {
          eventLatencyId = it.id;
          break;
        }
      }

      const possibleSlices =
          await getScrollJankSlices(this.engine, eventLatencyId);
      // We may not get any slices if the EventLatency doesn't indicate any
      // jank occurred.
      if (possibleSlices.length > 0) {
        this.jankySlice = possibleSlices[0];

        // Using the eventLatencyId, we can also get the cause and possible
        // subcause of jank.
        await this.loadScrollJankCause(eventLatencyId);
      }
    }
  }

  private async loadScrollJankCause(eventLatencyId: number) {
    const cause = await getScrollJankCauseStage(this.engine, eventLatencyId);
    if (exists(cause)) {
      this.causeWidget =
          await buildWidgetForScrollJankCauses(this.engine, cause);
    }
  }

  private getLinksSection(): m.Child {
    return m(
        Section,
        {title: 'Quick links'},
        m(
            Tree,
            m(TreeNode, {
              left: exists(this.sliceDetails) ?
                  sliceRef(
                      this.sliceDetails,
                      'EventLatency in context of other Input events') :
                  'EventLatency in context of other Input events',
              right: exists(this.sliceDetails) ? '' : 'N/A',
            }),
            m(TreeNode, {
              left: exists(this.jankySlice) ? getSliceForTrack(
                                                  this.jankySlice,
                                                  ScrollJankV3Track.kind,
                                                  'Jank Interval') :
                                              'Jank Interval',
              right: exists(this.jankySlice) ? '' : 'N/A',
            }),
            ),
    );
  }

  private getDescriptionText(): m.Child {
    if (this.name == EVENT_LATENCY_SLICE_NAME ||
        this.name == JANKY_LATENCY_NAME) {
      return m(
          MultiParagraphText,
          m(TextParagraph, {
            text:
                `EventLatency tracks the latency of handling a given input event
                 (Scrolls, Touches, Taps, etc). Ideally from when the input was
                 read by the hardware to when it was reflected on the screen.`,
          }),
          m(TextParagraph, {
            text: `Note however the concept of coalescing or terminating early.
                 This occurs when we receive multiple events or handle them
                 quickly by converting them into a different event. Such as a
                 TOUCH_MOVE being converted into a GESTURE_SCROLL_UPDATE type,
                 or a multiple GESTURE_SCROLL_UPDATE events being formed into a
                 single frame at the end of the
                 RendererCompositorQueuingDelay.`,
          }),
          m(TextParagraph, {
            text: `*Important:* On some platforms (MacOS) we do not get feedback
                 on when something is presented on the screen so the timings are
                 only accurate for what we know on a given platform.`,
          }),
      );
    } else {
      const eventLatencyDetails =
          ScrollJankCauseMap.getEventLatencyDetails(this.name);
      return m(TextParagraph, {
        text: eventLatencyDetails.description,
      });
    }
  }

  viewTab() {
    if (exists(this.sliceDetails)) {
      const slice = this.sliceDetails;

      const rightSideWidgets: m.Child[] = [];
      rightSideWidgets.push(
          m(Section,
            {title: 'Description'},
            m('.div', this.getDescriptionText())));
      if (exists(this.causeWidget)) {
        rightSideWidgets.push(this.causeWidget);
      }
      rightSideWidgets.push(this.getLinksSection());

      return m(
          DetailsShell,
          {
            title: 'Slice',
            description: this.name,
          },
          m(GridLayout,
            m(GridLayoutColumn,
              renderDetails(slice),
              renderArguments(this.engine, slice)),
            m(GridLayoutColumn, rightSideWidgets)),
      );
    } else {
      return m(DetailsShell, {title: 'Slice', description: 'Loading...'});
    }
  }

  isLoading() {
    return !this.loaded;
  }

  getTitle(): string {
    return `Current Selection`;
  }
}

bottomTabRegistry.register(EventLatencySliceDetailsPanel);
