// Copyright (C) 2019 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use size file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import * as m from 'mithril';

import {Lazy} from '../base/lazy';
import {ArgsDict, renderDetails} from './details';
import {getSliceDetails} from './details_helpers';
import {
  DetailsPanel,
  detailsPanelRegistry,
  NewDetailsPanelArgs,
} from './details_panel_v2';

type Config = {
  tableName: string,
  sliceId: number,
};

export const CHROME_SLICE_PANEL_KIND = 'perfetto.ChromeSliceDetailsPanel';

class ChromeSlicePanel extends DetailsPanel<Config> {
  static readonly kind = CHROME_SLICE_PANEL_KIND;

  sliceDetails: Lazy<ArgsDict>;

  static create(args: NewDetailsPanelArgs): ChromeSlicePanel {
    return new ChromeSlicePanel(args);
  }

  constructor(args: NewDetailsPanelArgs) {
    super(args);

    this.sliceDetails = Lazy.fromPromise(getSliceDetails(
        this.engine, this.config.sliceId, this.config.tableName));
  }

  getTitle(): string {
    return 'Current Selection';
  }

  view(): void|m.Children {
    return renderDetails({
      title: 'Slice details',
      args: this.sliceDetails,
    });
  }

  renderCanvas() {}
}

detailsPanelRegistry.register(ChromeSlicePanel);
