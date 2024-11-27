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
import {assetSrc} from '../../base/assets';
import {RecordConfigManager} from './recording_manager';
import {ProbeSetting, RecordingConfigProbe} from './config/config_interfaces';
import {exists, getOrCreate} from '../../base/utils';

export interface ProbeAttrs {
  cfgMgr: RecordConfigManager;
  probe: RecordingConfigProbe;
}

export class Probe implements m.ClassComponent<ProbeAttrs> {
  view({attrs}: m.CVnode<ProbeAttrs>) {
    const onToggle = (enabled: boolean) => {
      if (enabled) {
        attrs.cfgMgr.probesEnabled.add(attrs.probe.id);
      } else {
        attrs.cfgMgr.probesEnabled.delete(attrs.probe.id);
      }
      m.redraw(); // DNS
    };

    const probe = attrs.probe;
    const enabled = attrs.cfgMgr.probesEnabled.has(attrs.probe.id);
    const compact =
      !exists(probe.description) &&
      !exists(probe.image) &&
      (probe.settings ?? []).length === 0;
    return m(
      `.probe${compact ? '.compact' : ''}${enabled ? '.enabled' : ''}`,
      probe.image &&
        m('img', {
          src: assetSrc(`assets/${probe.image}`),
          onclick: () => onToggle(!enabled),
        }),
      m(
        'label',
        m(`input[type=checkbox]`, {
          checked: enabled,
          oninput: (e: InputEvent) => {
            onToggle((e.target as HTMLInputElement).checked);
          },
        }),
        m('span', probe.title),
      ),
      compact
        ? ''
        : m(
            `div${probe.image ? '' : '.extended-desc'}`,
            m(
              'div',
              probe.description,
              probe.docsLink && m(DocsChip, {href: probe.docsLink}),
            ),
            m(
              '.probe-config',
              (attrs.probe.settings ?? []).map((s) =>
                this.renderProbeSetting(attrs, s),
              ),
            ),
          ),
    );
  }

  private renderProbeSetting(attrs: ProbeAttrs, ps: ProbeSetting) {
    const key = RecordConfigManager.getProbeSettingKey(attrs.probe, ps);
    const psState = getOrCreate(attrs.cfgMgr.probeSetting, key, () =>
      ps.schema.parse({}),
    );
    return ps.render(psState);
  }
}

interface DocsChipAttrs {
  href: string;
}

class DocsChip implements m.ClassComponent<DocsChipAttrs> {
  view({attrs}: m.CVnode<DocsChipAttrs>) {
    return m(
      'a.inline-chip',
      {href: attrs.href, title: 'Open docs in new tab', target: '_blank'},
      m('i.material-icons', 'info'),
      ' Docs',
    );
  }
}
