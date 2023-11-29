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
import {
  ColumnDescriptor,
  Table,
  TableData,
  widgetColumn,
} from '../../frontend/tables/table';
import {NUM, STR} from '../../trace_processor/query_result';
import {DetailsShell} from '../../widgets/details_shell';
import {GridLayout, GridLayoutColumn} from '../../widgets/grid_layout';
import {Section} from '../../widgets/section';
import {MultiParagraphText, TextParagraph} from '../../widgets/text_paragraph';
import {Tree, TreeNode} from '../../widgets/tree';

import {
  getCauseLink,
  getScrollJankCauseStage,
  getScrollJankCauseTracks,
  ScrollJankCauseStage,
  ScrollJankCauseTrack,
} from './scroll_jank_cause_link_utils';
import {ScrollJankCauseMap} from './scroll_jank_cause_map';
import {
  getScrollJankSlices,
  getSliceForTrack,
  ScrollJankSlice,
} from './scroll_jank_slice';
import {ScrollJankV3Track} from './scroll_jank_v3_track';

export class EventLatencySliceDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'dev.perfetto.EventLatencySliceDetailsPanel';

  private loaded = false;
  private name = '';

  private sliceDetails?: SliceDetails;
  private jankySlice?: ScrollJankSlice;

  private scrollJankCause: ScrollJankCauseStage|undefined;
  private scrollJankCauseTracks: ScrollJankCauseTrack[] = [];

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
  // from any EventLatency/descendant cause or sub-cause slice.
  async loadJankDetails() {
    if (!this.sliceDetails) return;
    // Get the id for the top-level EventLatency slice (this or parent), as
    // this id is used in the ScrollJankV3 track to identify the corresponding
    // janky interval.
    let eventLatencyId = -1;
    if (this.sliceDetails.name == 'EventLatency') {
      eventLatencyId = this.sliceDetails.id;
    } else {
      eventLatencyId = await this.getOldestAncestorSliceId();
    }

    const possibleSlices =
        await getScrollJankSlices(this.engine, eventLatencyId);
    // We may not get any slices if the EventLatency doesn't indicate any
    // jank occurred.
    if (possibleSlices.length > 0) {
      const jankySlice = possibleSlices[0];

      const queryResult = await this.engine.query(`
        SELECT
          IFNULL(sub_cause_of_jank, IFNULL(cause_of_jank, 'Unknown')) AS cause
        FROM chrome_janky_frame_presentation_intervals s
        WHERE s.event_latency_id = ${eventLatencyId};
      `);

      const iter = queryResult.firstRow({
        cause: STR,
      });

      // We only want jank details (and cause links) from top level EventLatency
      // slices, or cause slices. If a sub-cause exists, then the link should
      // be available there, instead of the cause.
      const isJankCauseOrParent = this.sliceDetails.name == 'EventLatency' ||
          this.sliceDetails.name == iter.cause;
      if (isJankCauseOrParent) {
        this.jankySlice = jankySlice;
        // Using the eventLatencyId, we can also get the cause and possible
        // subcause of jank.
        await this.loadScrollJankCause(eventLatencyId);
      }
    }
  }

  private async getOldestAncestorSliceId(): Promise<number> {
    let eventLatencyId = -1;
    if (!this.sliceDetails) return eventLatencyId;
    const queryResult = await this.engine.query(`
      SELECT
        id
      FROM ancestor_slice(${this.sliceDetails.id})
      WHERE name = 'EventLatency'
    `);

    const it = queryResult.iter({
      id: NUM,
    });

    for (; it.valid(); it.next()) {
      eventLatencyId = it.id;
      break;
    }

    return eventLatencyId;
  }

  private async loadScrollJankCause(eventLatencyId: number) {
    this.scrollJankCause = await getScrollJankCauseStage(
        this.engine, asSliceSqlId(eventLatencyId));
    if (!this.scrollJankCause) return;
    this.scrollJankCauseTracks =
        await getScrollJankCauseTracks(this.engine, this.scrollJankCause);
  }

  private getStageDescriptionOrCauseLinks(): m.Child {
    if (this.scrollJankCause) {
      return this.getCauseLinks();
    } else {
      return this.getStageDescription();
    }
  }

  private getStageDescription(): m.Child {
    if (!this.sliceDetails) return undefined;
    const details =
        ScrollJankCauseMap.getEventLatencyDetails(this.sliceDetails.name);
    if (details === undefined) return undefined;
    return m(
        Section,
        {title: `EventLatency Stage: ${this.sliceDetails.name}`},
        m(TextParagraph, {text: details.description}));
  }

  private getCauseLinks(): m.Child {
    if (!this.scrollJankCause) return undefined;
    const causeDetails =
        ScrollJankCauseMap.getEventLatencyDetails(this.scrollJankCause.name);
    if (causeDetails === undefined) return undefined;

    const jankDetails: m.Child[] = [];
    jankDetails.push(m(TextParagraph, {text: causeDetails.description}));

    interface CauseRow {
      causeThread: m.Child;
      description: m.Child;
    }

    const columns: ColumnDescriptor<CauseRow>[] = [
      widgetColumn<CauseRow>('Relevant Thread', (x) => x.causeThread),
      widgetColumn<CauseRow>('Description', (x) => x.description),
    ];

    const causeLinks: CauseRow[] = [];

    for (let i = 0; i < this.scrollJankCauseTracks.length; i++) {
      const causeTrack = this.scrollJankCauseTracks[i];
      const widget = getCauseLink(
          causeTrack.trackId,
          this.scrollJankCause.ts,
          this.scrollJankCause.dur,
          causeTrack.thread);
      let description: m.Child = '';
      if (i == 0 ||
          causeTrack.thread != this.scrollJankCauseTracks[i - 1].thread) {
        description = m(TextParagraph, {text: causeTrack.causeDescription});
      }
      causeLinks.push({
        causeThread: widget,
        description: description,
      });
    }

    const tableData = new TableData(causeLinks);

    if (causeLinks.length > 0) {
      jankDetails.push(m(Table, {
        data: tableData,
        columns: columns,
      }));
    }

    return m(
        Section,
        {title: `Jank Cause: ${this.scrollJankCause.name}`},
        jankDetails);
  }

  private getLinksSection(): m.Child {
    return m(
        Section,
        {title: 'Quick links'},
        m(
            Tree,
            m(TreeNode, {
              left: this.sliceDetails ?
                  sliceRef(
                      this.sliceDetails,
                      'EventLatency in context of other Input events') :
                  'EventLatency in context of other Input events',
              right: this.sliceDetails ? '' : 'N/A',
            }),
            m(TreeNode, {
              left: this.jankySlice ? getSliceForTrack(
                                          this.jankySlice,
                                          ScrollJankV3Track.kind,
                                          'Jank Interval') :
                                      'Jank Interval',
              right: this.jankySlice ? '' : 'N/A',
            }),
            ),
    );
  }

  private getDescriptionText(): m.Child {
    return m(
        MultiParagraphText,
        m(TextParagraph, {
          text: `EventLatency tracks the latency of handling a given input event
                 (Scrolls, Touches, Taps, etc). Ideally from when the input was
                 read by the hardware to when it was reflected on the screen.`,
        }),
        m(TextParagraph, {
          text:
              `Note however the concept of coalescing or terminating early. This
               occurs when we receive multiple events or handle them quickly by
               converting them into a different event. Such as a TOUCH_MOVE
               being converted into a GESTURE_SCROLL_UPDATE type, or a multiple
               GESTURE_SCROLL_UPDATE events being formed into a single frame at
               the end of the RendererCompositorQueuingDelay.`,
        }),
        m(TextParagraph, {
          text:
              `*Important:* On some platforms (MacOS) we do not get feedback on
               when something is presented on the screen so the timings are only
               accurate for what we know on a given platform.`,
        }),
    );
  }

  viewTab() {
    if (this.sliceDetails) {
      const slice = this.sliceDetails;

      const rightSideWidgets: m.Child[] = [];
      rightSideWidgets.push(
          m(Section,
            {title: 'Description'},
            m('.div', this.getDescriptionText())));

      const stageWidget = this.getStageDescriptionOrCauseLinks();
      if (stageWidget) {
        rightSideWidgets.push(stageWidget);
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
