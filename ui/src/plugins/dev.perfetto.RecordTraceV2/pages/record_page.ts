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
import {PageAttrs} from '../../../public/page';
import {RecordingManager} from '../recording_manager';
import {Icon} from '../../../widgets/icon';
import {RecordSubpage} from '../config/config_interfaces';
import {Probe} from './probe_renderer';

export type RecordPageAttrs = PageAttrs & {
  getRecordingManager: () => RecordingManager;
};

const DEFAULT_SUBPAGE = 'target_selector';

// By design this interface overlaps with RecordConfigSection so we can use the
// same for custom subpages (record, config) and the probe settings.
interface MenuEntry {
  readonly id: string;
  readonly icon: string;
  readonly title: string;
  readonly subtitle: string;
}

export class RecordPageV2 implements m.ClassComponent<RecordPageAttrs> {
  private recMgr: RecordingManager;
  private subpage: string = DEFAULT_SUBPAGE;

  constructor({attrs}: m.CVnode<RecordPageAttrs>) {
    this.recMgr = attrs.getRecordingManager();
  }

  view({attrs}: m.CVnode<RecordPageAttrs>) {
    this.subpage =
      attrs.subpage.length > 0 ? attrs.subpage.substring(1) : DEFAULT_SUBPAGE;
    return m(
      '.record-page.v2',
      m(
        '.record-container',
        // m(
        //   '.record-header',
        //   m('.top-part', m(Targets, attrs)), //
        // ),
        m(
          '.record-container-content',
          this.renderMenu(), //
          this.renderSubPage(), //
        ),
      ),
    );
  }

  private renderSubPage(): m.Children {
    const page = this.recMgr.pages.get(this.subpage);
    if (page === undefined) {
      return m('.record-section', `Invalid subpage /record/${this.subpage}`);
    }
    return [
      m(
        '.record-section.active',
        {id: page.id, key: page.id},
        this.renderSubpage(page),
      ),
    ];
  }

  private renderSubpage(page: RecordSubpage): m.Children {
    switch (page.kind) {
      case 'PROBES_PAGE':
        return page.probes.map((probe) =>
          m(Probe, {cfgMgr: this.recMgr.recordConfig, probe}),
        );
      case 'CUSTOM_PAGE':
        return page.render();
    }
  }

  private renderMenu() {
    const pages = Array.from(this.recMgr.pages.values());
    return m(
      '.record-menu',
      {
        // class: recInProgress ? 'disabled' : '',
        // onclick: () => scheduleFullRedraw(),
      },
      m('header', 'Record settings'),
      m(
        'ul',
        pages
          .filter((p) => p.kind === 'CUSTOM_PAGE')
          .map((rc) => this.renderMenuEntry(rc)),
      ),
      m('header', 'Probes'),
      m(
        'ul',
        pages
          .filter((p) => p.kind === 'PROBES_PAGE')
          .map((rc) => this.renderMenuEntry(rc)),
      ),
    );
  }

  private renderMenuEntry(rc: MenuEntry) {
    return m(
      `a[href="#!/record/${rc.id}"]`,
      m(
        `li${this.subpage === rc.id ? '.active' : ''}`,
        m(Icon, {icon: rc.icon}),
        m('.title', rc.title),
        m('.sub', rc.subtitle),
      ),
    );
  }
}
