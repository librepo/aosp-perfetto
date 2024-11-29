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
import {PageAttrs} from '../../public/page';
import {RecordingManager} from './recording_manager';
import {TargetSelectionPage} from './target_selection_page';
import {Icon} from '../../widgets/icon';
import {RecordConfigSection} from './config/config_interfaces';
import {Probe} from './probe_renderer';
import {CmdlineInstructionsPage} from './cmdline_instructions_page';
import {BufferConfigPage} from './buffer_config_page';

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

interface CfgAttrs {
  recMgr: RecordingManager;
}
interface ConfigEntry extends MenuEntry {
  renderer: m.ComponentTypes<CfgAttrs>;
}

const TRACE_CONFIG_ENTRIES: ConfigEntry[] = [
  {
    id: 'target_selector',
    icon: 'cable',
    title: 'Target device',
    subtitle: 'Live recording via USB/WebSocket',
    renderer: TargetSelectionPage,
  },
  {
    id: 'config',
    icon: 'tune',
    title: 'Buffers and duration',
    subtitle: 'Buffer mode, size and duration',
    renderer: BufferConfigPage,
  },
  {
    id: 'cmdline',
    icon: 'terminal',
    title: 'Cmdline instructions',
    subtitle: 'Show cmdline instructions',
    renderer: CmdlineInstructionsPage,
  },
];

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

  private renderSubPage() {
    let sectionContent: m.Children;
    let sectionId: string | undefined = undefined;

    const cfgSection = TRACE_CONFIG_ENTRIES.find((c) => c.id === this.subpage);
    const recSection = this.recMgr.recordConfig.sections.get(this.subpage);
    if (cfgSection !== undefined) {
      sectionId = cfgSection.id;
      sectionContent = m(cfgSection.renderer, {recMgr: this.recMgr});
    } else if (recSection !== undefined) {
      sectionContent = this.renderRecordConfigSection(recSection);
      sectionId = recSection.id;
    } else {
      sectionContent = m('div', `Invalid subpage /record/${this.subpage}`);
    }
    return [
      m(
        '.record-section.active',
        {id: sectionId, key: sectionId},
        sectionContent,
      ),
    ];
  }

  private renderRecordConfigSection(recSection: RecordConfigSection) {
    return recSection.probes.map((probe) =>
      m(Probe, {cfgMgr: this.recMgr.recordConfig, probe}),
    );
  }

  private renderMenu() {
    const cfgSections = Array.from(this.recMgr.recordConfig.sections.values());
    return m(
      '.record-menu',
      {
        // class: recInProgress ? 'disabled' : '',
        // onclick: () => scheduleFullRedraw(),
      },
      m('header', 'Trace config'),
      m(
        'ul',
        TRACE_CONFIG_ENTRIES.map((ce) => this.renderMenuEntry(ce)),
      ),
      m('header', 'Probes'),
      m(
        'ul',
        cfgSections.map((rc) => this.renderMenuEntry(rc)),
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
