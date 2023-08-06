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

import {channelChanged, getNextChannel, setChannel} from '../common/channels';
import {raf} from '../core/raf_scheduler';
import {isBooleanSetting, Setting, settings} from '../core/settings';

import {Anchor} from './anchor';
import {classNames} from './classnames';
import {copyToClipboard} from './clipboard';
import {createPage, PageAttrs} from './pages';
import {Button} from './widgets/button';
import {Callout} from './widgets/callout';
import {Editor, Language} from './widgets/editor';
import {MenuItem, PopupMenu2} from './widgets/menu';
import {Select} from './widgets/select';
import {Tab, TabNav} from './widgets/tabs';

const RELEASE_PROCESS_URL =
    'https://perfetto.dev/docs/visualization/perfetto-ui-release-process';

// List of onload commands
// List of plugins
// timestamp (enum)
// json-schema
// plugin settings

interface SettingsWrapperAttrs {
  title: string;
  description: any;
  className?: string;
  isOverridden?: boolean;
  setting?: Setting<unknown>;
}

class SettingsWrapper implements m.ClassComponent<SettingsWrapperAttrs> {
  view({attrs, children}: m.Vnode<SettingsWrapperAttrs>) {
    const {setting, title, description, className, isOverridden} = attrs;
    const classes = classNames(
        'pf-settings-wrapper',
        isOverridden ? 'pf-settings-wrapper-overridden' : undefined,
        className,
    );
    const id = setting?.id;
    return m(
        '',
        {class: classes},
        m(
            '.pf-settings-wrapper-title',
            title,
            ' ',
            id && m(Anchor, {id, href: `#!/settings#${id}`}, '#'),
            ),
        m('.pf-settings-wrapper-description', description),
        m('.pf-settings-wrapper-control', children),
        setting && m('.pf-settings-wrapper-meta', m(SettingMeta, {setting})),
    );
  }
}

interface SettingMetaAttrs {
  setting: Setting<unknown>;
}

class SettingMeta implements m.ClassComponent<SettingMetaAttrs> {
  view({attrs}: m.Vnode<SettingMetaAttrs>) {
    const {setting} = attrs;
    return m(
        PopupMenu2,
        {
          trigger: m(Button, {
            icon: 'settings',
            minimal: true,
          }),
        },
        m(MenuItem, {
          label: 'Reset setting',
          onclick: () => setting.reset(),
        }),
        m(MenuItem, {
          label: 'Copy as JSON',
          onclick: () => copyToClipboard(setting.asJson()),
        }),
        m(MenuItem, {
          label: 'Copy setting id',
          onclick: () => copyToClipboard(setting.id),
        }),
    );
  }
}

interface BoolControlAttrs {
  setting: Setting<boolean>;
}

class BoolControl implements m.ClassComponent<BoolControlAttrs> {
  view({attrs}: m.Vnode<BoolControlAttrs>) {
    const {setting} = attrs;
    return m(
        Select,
        {
          onchange: (e: Event) => {
            const el = e.target as HTMLSelectElement;
            const value = el.value;
            if (value === 'default') {
              setting.reset();
            } else if (value === 'true') {
              setting.set(true);
            } else if (value === 'false') {
              setting.set(false);
            } else {
              throw new Error(`Unknown value ${value}`);
            }
            raf.scheduleFullRedraw();
          },
        },
        m('option', {
          value: 'default',
          label: `Default (${setting.defaultValue})`,
          selected: !setting.isOverridden(),
        }),
        m('option', {
          value: 'false',
          label: 'False',
          selected: setting.isOverridden() && !setting.get(),
        }),
        m('option', {
          value: 'true',
          label: 'True',
          selected: setting.isOverridden() && setting.get(),
        }),
    );
  }
}

interface ManualControlAttrs {
  setting: Setting<unknown>;
}

class ManualControl implements m.ClassComponent<ManualControlAttrs> {
  view() {
    return m(Anchor, {href: '#!/settings/json'}, 'Edit the JSON manualy.');
  }
}

interface SettingEntryAttrs {
  setting: Setting<unknown>;
}

class SettingEntry implements m.ClassComponent<SettingEntryAttrs> {
  view({attrs}: m.CVnode<SettingEntryAttrs>) {
    const {setting} = attrs;
    if (isBooleanSetting(setting)) {
      return m(
          SettingsWrapper,
          {
            title: setting.name,
            description: setting.description,
            isOverridden: setting.isOverridden(),
            className: 'pf-settings-wrapper-inline',
            setting,
          },
          m(BoolControl, {setting}),
      );
    }

    return m(
        SettingsWrapper,
        {
          title: setting.name,
          description: setting.description,
          setting,
        },
        m(ManualControl, {setting}),
    );
  }
}

function groupSettings(settings: Setting<unknown>[]):
    Map<string, Setting<unknown>[]> {
  const result = new Map<string, Setting<unknown>[]>();
  for (const s of settings) {
    let groupName = '';
    const i = s.id.indexOf('.');
    if (i !== -1) {
      groupName = s.id.slice(0, i);
    }
    let group = result.get(groupName);
    if (group === undefined) {
      group = [];
      result.set(groupName, group);
    }
    group.push(s);
  }
  return result;
}

class SettingsList implements m.ClassComponent<{}> {
  view(_: m.Vnode<{}>) {
    const needsReload = channelChanged();
    const current = getNextChannel();
    const allSettings = settings.allSettings();
    const groups = groupSettings(allSettings);
    return m(
        '.pf-settings-content-wrapper',
        m(
            '.pf-settings-content',
            needsReload &&
                m('',
                  m(Callout,
                    {
                      icon: 'info',
                    },
                    'Please reload for your changes to take effect')),
            m(
                SettingsWrapper,
                {
                  title: 'Release channel',
                  description: [
                    'Which release channel of the UI to use. See ',
                    m('a',
                      {
                        href: RELEASE_PROCESS_URL,
                      },
                      'Release Process'),
                    ' for more information.',
                  ],
                },
                m(
                    Select,
                    {
                      onchange: (e: Event) => {
                        const el = e.target as HTMLSelectElement;
                        setChannel(el.value);
                        raf.scheduleFullRedraw();
                      },
                    },
                    m('option', {
                      value: 'stable',
                      label: 'Stable (default)',
                      selected: current === 'stable',
                    }),
                    m('option', {
                      value: 'canary',
                      label: 'Canary',
                      selected: current === 'canary',
                    }),
                    m('option', {
                      value: 'autopush',
                      label: 'Autopush',
                      selected: current === 'autopush',
                    }),
                    ),
                ),
            m(
                Button,
                {
                  onclick: () => {
                    settings.save({});
                    raf.scheduleFullRedraw();
                  },
                  label: 'Reset all',
                  className: 'pf-reset-all-settings',
                },
                ),
            [...groups.keys()].map(
                (group) =>
                    [m('.pf-settings-header', group, ' settings'),
                     groups.get(group)!.map((setting) => {
                       return m(SettingEntry, {
                         setting,
                       });
                     }),
    ]),
            ));
  }
}

export const SettingsPage = createPage({
  view({attrs}: m.Vnode<PageAttrs>) {
    const isJson = attrs.subpage === '/json';
    return m(
        '.pf-settings-page',
        m(
            TabNav,
            m(Tab, {
              onclick: () => location.href = '#!/settings',
              label: 'Settings',
              active: !isJson,
            }),
            m(Tab, {
              onclick: () => location.href = '#!/settings/json',
              label: '.json',
              active: isJson,
            }),
            ),
        isJson ? m(Editor, {
          initialText: settings.loadPending(),
          language: Language.JSON,
          onUpdate: (text: string) => {
            settings.savePending(text);
            raf.scheduleFullRedraw();
          },
        }) :
                 m(SettingsList),
    );
  },
});
