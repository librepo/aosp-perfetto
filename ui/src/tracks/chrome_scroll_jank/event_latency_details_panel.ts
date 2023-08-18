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
import {NUM, STR} from '../../common/query_result';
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
import {DetailsShell} from '../../frontend/widgets/details_shell';
import {GridLayout, GridLayoutColumn} from '../../frontend/widgets/grid_layout';
import {Section} from '../../frontend/widgets/section';
import {Tree, TreeNode} from '../../frontend/widgets/tree';

import {ScrollJankCauseLinker} from './scroll_jank_cause_linker';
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
  private causeLinker: ScrollJankCauseLinker;

  private sliceDetails?: SliceDetails;
  private jankySlice?: ScrollJankSlice;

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

    this.causeLinker = await ScrollJankCauseLinker.createScrollJankCauseLinker(
        this.name, this.config.id, this.config.sqlTableName, this.engine);
    await this.loadSlice();
    await this.loadJankSlice();
    this.loaded = true;
  }

  async loadSlice() {
    this.sliceDetails =
        await getSlice(this.engine, asSliceSqlId(this.config.id));
    raf.scheduleRedraw();
  }

  async loadJankSlice() {
    if (exists(this.sliceDetails)) {
      // Get the id for the top-level EventLatency slice (this or parent), as
      // this id is used in the ScrollJankV3 track to identify the corresponding
      // janky interval.
      let eventLatencyId = -1;
      if (this.sliceDetails.name == 'EventLatency') {
        eventLatencyId = this.sliceDetails.id;
      } else {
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
      }

      const possibleSlices =
          await getScrollJankSlices(this.engine, eventLatencyId);
      // We may not get any slices if the EventLatency doesn't indicate any
      // jank occurred.
      if (possibleSlices.length > 0) {
        this.jankySlice = possibleSlices[0];
      }
    }
  }

  private renderScrollJankInfo(): m.Child {
    return m(
        Section,
        {title: 'Scroll Jank Details'},
        this.causeLinker.buildCauseWidget());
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

  viewTab() {
    if (exists(this.sliceDetails)) {
      const slice = this.sliceDetails;

      const rightSideWidgets: m.Child[] = [];
      // TODO: add slice description
      if (this.causeLinker.isJankyLatency()) {
        rightSideWidgets.push(this.renderScrollJankInfo());
      }
      rightSideWidgets.push(this.getLinksSection());

      return m(
          DetailsShell,
          {
            title: 'Slice',
            description: this.name,
          },
          m(GridLayout,
            m(
                GridLayoutColumn,
                renderDetails(slice),
                renderArguments(this.engine, slice),
                ),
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

  renderTabCanvas() {
    return;
  }
}

bottomTabRegistry.register(EventLatencySliceDetailsPanel);
