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

import {NUM, STR} from '../../trace_processor/query_result';
import {raf} from '../../core/raf_scheduler';
import {
  BottomTab,
  bottomTabRegistry,
  NewBottomTabArgs,
} from '../../frontend/bottom_tab';
import {
  GenericSliceDetailsTabConfig,
} from '../../frontend/generic_slice_details_tab';
import {
  InteractionDetailsFactory,
  InteractionType,
} from './interaction_details_factory';

function convertToInteractionType(cuiType: string): InteractionType {
  switch (cuiType) {
    case InteractionType.PAGE_LOAD:
      return InteractionType.PAGE_LOAD;
    default:
      return InteractionType.UNKNOWN;
  }
}

export class CriticalUserInteractionDetailsPanel extends
    BottomTab<GenericSliceDetailsTabConfig> {
  static readonly kind = 'org.perfetto.CriticalUserInteractionDetailsPanel';
  private name = 'Interaction';
  private detailsWidget: m.Child;
  private loaded = false;

  static create(args: NewBottomTabArgs): CriticalUserInteractionDetailsPanel {
    return new CriticalUserInteractionDetailsPanel(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loadDetails();
  }

  private async loadDetails() {
    const queryResult = await this.engine.query(`
      SELECT
        scoped_id AS scopedId,
        name
      FROM ${this.config.sqlTableName}
      WHERE id = ${this.config.id}`);

    const iter = queryResult.firstRow({
      scopedId: NUM,
      name: STR,
    });

    this.name = iter.name;
    const detailsBuilder = InteractionDetailsFactory.createInteractionDetails(
        convertToInteractionType(this.name), this.engine, iter.scopedId);
    this.detailsWidget = await detailsBuilder.loadDetails();
    this.loaded = true;
    raf.scheduleFullRedraw();
  }

  viewTab() {
    if (this.isLoading() || this.detailsWidget === undefined) {
      return m('h2', 'Loading');
    }

    return m('.div', this.detailsWidget);
  }

  getTitle(): string {
    return this.config.title;
  }

  isLoading() {
    return !this.loaded;
  }
}

bottomTabRegistry.register(CriticalUserInteractionDetailsPanel);
