// Copyright (C) 2018 The Android Open Source Project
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
import {featureFlags} from '../core/feature_flags';
import {PageWithTraceImplAttrs} from '../core/page_manager';
import {TabPanel} from './tab_panel';
import {TimelineComponent} from './timeline';
import {OverviewTimelinePanel} from './overview_timeline_panel';
import {VirtualOverlayCanvas} from './overlay_canvas';

const OVERVIEW_PANEL_FLAG = featureFlags.register({
  id: 'overviewVisible',
  name: 'Overview Panel',
  description: 'Show the panel providing an overview of the trace',
  defaultValue: true,
});

export class ViewerPage implements m.ClassComponent<PageWithTraceImplAttrs> {
  private readonly overviewTimeline: OverviewTimelinePanel;

  constructor({attrs}: m.Vnode<PageWithTraceImplAttrs>) {
    this.overviewTimeline = new OverviewTimelinePanel(attrs.trace);
  }

  view({attrs}: m.CVnode<PageWithTraceImplAttrs>) {
    return m(
      '.pf-viewer-page.page',
      OVERVIEW_PANEL_FLAG.get() &&
        m(
          VirtualOverlayCanvas,
          {
            onCanvasRedraw: (ctx, size) => {
              this.overviewTimeline.renderCanvas(ctx, size);
            },
          },
          this.overviewTimeline.render(),
        ),
      m(TimelineComponent, {trace: attrs.trace}),
      m(TabPanel, {trace: attrs.trace}),
    );
  }
}
