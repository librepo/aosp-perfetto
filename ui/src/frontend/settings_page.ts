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
import {Setting, settings} from '../core/settings';

import {createPage, PageAttrs} from './pages';
import {Button} from '../widgets/button';
import {Callout} from '../widgets/callout';
import {Editor} from '../widgets/editor';
import {Select} from '../widgets/select';
import {Tab, TabNav} from '../widgets/tabs';

const RELEASE_PROCESS_URL =
    'https://perfetto.dev/docs/visualization/perfetto-ui-release-process';

const foo = settings.register({
  id: 'foo',
  name: 'The foo setting',
  description: 'is great',
  defaultValue: false,
});

const bar = settings.register({
  id: 'bar',
  name: 'The bar setting',
  description: 'is great',
  defaultValue: true,
});

interface SettingsControlAttrs {
  title: string;
  description: any;
}

class SettingsControl implements m.ClassComponent<SettingsControlAttrs> {
  view({attrs, children}: m.Vnode<SettingsControlAttrs>) {
    const {title, description} = attrs;
    return m(
        '.pf-settings-control',
        m('.pf-settings-control-title', title),
        m('.pf-settings-control-widget', children),
        m('.pf-settings-control-description', description),
    );
  }
}

interface BooleanSettingAttrs {
  setting: Setting<unknown>;
}

class BooleanSetting implements m.ClassComponent<BooleanSettingAttrs> {
  view({attrs}: m.Vnode<BooleanSettingAttrs>) {
    const {setting} = attrs;
    const s = setting;
    return m(
        Select,
        {
          onchange: (e: Event) => {
            const el = e.target as HTMLSelectElement;
            const value = el.value;
            if (value === 'default') {
              s.reset();
            } else if (value === 'true') {
              s.set(true);
            } else if (value === 'false') {
              s.set(false);
            } else {
              throw new Error(`Unknown value ${value}`);
            }
            raf.scheduleFullRedraw();
          },
        },
        m('option', {
          value: 'default',
          label: `Default (${s.defaultValue})`,
          selected: !s.isOverridden(),
        }),
        m('option', {
          value: 'false',
          label: 'False',
          selected: s.isOverridden() && !s.get(),
        }),
        m('option', {
          value: 'true',
          label: 'True',
          selected: s.isOverridden() && s.get(),
        }),
    );
  }
}

class SettingsList implements m.ClassComponent<{}> {
  view(_: m.Vnode<{}>) {
    const needsReload = channelChanged();
    const current = getNextChannel();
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
                SettingsControl,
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
                  className: 'pf-reset-settings',
                },
                ),
            settings.allSettings().map((setting) => {
              return m(
                  SettingsControl,
                  {title: setting.name, description: setting.description},
                  m(BooleanSetting, {setting}),
              );
            }),
            ));
  }
}

export const SettingsPage = createPage({
  view({attrs}: m.Vnode<PageAttrs>) {
    const isJson = attrs.subpage === '/json';
    console.log(foo.get(), bar.get());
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
          onUpdate: (text: string) => {
            settings.savePending(text);
            raf.scheduleFullRedraw();
          },
        }) :
                 m(SettingsList),
    );
  },
});
