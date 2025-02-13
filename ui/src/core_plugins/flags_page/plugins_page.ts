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
import {copyToClipboard} from '../../base/clipboard';
import {assertUnreachable} from '../../base/logging';
import {exists} from '../../base/utils';
import {AppImpl} from '../../core/app_impl';
import {defaultPlugins} from '../../core/default_plugins';
import {PluginWrapper} from '../../core/plugin_manager';
import {PageAttrs} from '../../public/page';
import {Anchor} from '../../widgets/anchor';
import {Button, ButtonBar} from '../../widgets/button';
import {Chip} from '../../widgets/chip';
import {Intent} from '../../widgets/common';
import {MenuItem, PopupMenu} from '../../widgets/menu';
import {Page} from '../../widgets/page';
import {PopupPosition} from '../../widgets/popup';

enum SortOrder {
  ID,
  Slowest,
  Enabled,
  Disabled,
}

let sortOrder = SortOrder.ID;

function sortPlugins(registeredPlugins: ReadonlyArray<PluginWrapper>) {
  switch (sortOrder) {
    case SortOrder.Slowest:
      return registeredPlugins.concat([]).sort((a, b) => {
        return (
          (b.traceContext?.loadTimeMs ?? 0) - (a.traceContext?.loadTimeMs ?? 0)
        );
      });
    case SortOrder.ID:
      return registeredPlugins;
    case SortOrder.Enabled:
      return registeredPlugins.concat([]).sort((a, b) => {
        return (b.enabled ? 1 : 0) - (a.enabled ? 1 : 0);
      });
    case SortOrder.Disabled:
      return registeredPlugins.concat([]).sort((a, b) => {
        return (a.enabled ? 1 : 0) - (b.enabled ? 1 : 0);
      });
    default:
      assertUnreachable(sortOrder);
  }
}

function sortText(sortOrder: SortOrder) {
  switch (sortOrder) {
    case SortOrder.Slowest:
      return 'Startup time (slowest first)';
    case SortOrder.ID:
      return 'ID';
    case SortOrder.Enabled:
      return 'Enabled first';
    case SortOrder.Disabled:
      return 'Disabled first';
    default:
      assertUnreachable(sortOrder);
  }
}

export class PluginsPage implements m.ClassComponent<PageAttrs> {
  view() {
    const pluginManager = AppImpl.instance.plugins;
    const registeredPlugins = pluginManager.getAllPlugins();
    const needsRestart = registeredPlugins.some((p) => {
      return p.enableFlag.get() !== p.enabled;
    });
    const anyNonDefaults = registeredPlugins.some((p) => {
      return p.enableFlag.isOverridden();
    });
    const sorted = sortPlugins(registeredPlugins);
    return m(
      Page,
      {title: 'Plugins'},
      m(
        '.pf-plugins-page',
        m(
          '.pf-plugins-page__topbar',
          m(
            ButtonBar,
            needsRestart &&
              m(Button, {
                intent: Intent.Primary,
                icon: 'refresh',
                label: 'Reload required',
                onclick: () => location.reload(),
              }),
            m(Button, {
              icon: 'restore',
              disabled: !anyNonDefaults,
              label: 'Restore Defaults',
              title: anyNonDefaults
                ? 'Restore all plugins to their default enabled/disabled state'
                : 'All plugins are in their default state',
              onclick: () => {
                for (const plugin of registeredPlugins) {
                  plugin.enableFlag.reset();
                }
              },
            }),
          ),
          m(
            PopupMenu,
            {
              trigger: m(Button, {
                icon: 'sort',
                label: `Sort by ${sortText(sortOrder)}`,
              }),
            },
            m(MenuItem, {
              label: 'ID',
              active: sortOrder === SortOrder.ID,
              onclick: () => (sortOrder = SortOrder.ID),
            }),
            m(MenuItem, {
              label: 'Startup time (slowest first)',
              active: sortOrder === SortOrder.Slowest,
              onclick: () => (sortOrder = SortOrder.Slowest),
            }),
            m(MenuItem, {
              label: 'Enabled first',
              active: sortOrder === SortOrder.Enabled,
              onclick: () => (sortOrder = SortOrder.Enabled),
            }),
            m(MenuItem, {
              label: 'Disabled first',
              active: sortOrder === SortOrder.Disabled,
              onclick: () => (sortOrder = SortOrder.Disabled),
            }),
          ),
        ),
        m(
          '.pf-plugins-page__container',
          sorted.map((plugin) => this.renderPluginRow(plugin)),
        ),
      ),
    );
  }

  private renderPluginRow(plugin: PluginWrapper): m.Children {
    const pluginId = plugin.desc.id;
    const isDefault = defaultPlugins.includes(pluginId);
    const isActive = plugin.active;
    const loadTime = plugin.traceContext?.loadTimeMs;
    const parts = plugin.desc.id.split('.');
    const title = parts[parts.length - 1];
    return m(
      '.pf-plugins-page__entry',
      {
        className: isActive ? '' : 'pf-disabled',
      },
      m(
        '.pf-plugins-page__title-bar',
        m(
          '.pf-plugins-page__title',
          title,
          isDefault &&
            m(
              'span',
              m(Chip, {
                className: 'pf-plugins-page__chip',
                label: 'DEFAULT',
                rounded: true,
              }),
            ),
        ),
        m(
          '.pf-plugins-page__status-chips',
          exists(loadTime) &&
            m(
              'span',
              m(Chip, {
                className: 'pf-plugins-page__chip',
                label: `STARTUP ${loadTime.toFixed(1)} ms`,
              }),
            ),
          isActive &&
            m(
              'span',
              m(Chip, {
                className: 'pf-plugins-page__running-chip',
                label: 'RUNNING',
                icon: 'check_circle',
              }),
            ),
        ),
      ),
      m(
        '.pf-plugins-page__id',
        pluginId,
        m(Button, {
          icon: 'content_paste',
          onclick: () => {
            copyToClipboard(pluginId);
          },
          title: 'Copy to clipboard',
        }),
      ),
      // TODO(stevegolton): Restore this if we ever add plugin descriptions.
      // m(
      //   '.pf-plugins-page__description',
      //   'Lorem ipsum dolor sit amet, consectetur adipiscing elit. Pellentesque eu dictum arcu. Aliquam erat volutpat. Vestibulum a orci quis dui hendrerit ultrices. Duis semper lectus ex. Fusce id purus nec mi eleifend luctus vel vitae tortor. Proin nec erat non elit condimentum sagittis. Aliquam erat volutpat. Integer vitae rhoncus arcu. Etiam vel bibendum libero, id tempor risus',
      // ),
      m(
        '.pf-plugins-page__button-row',
        plugin.desc.dependencies
          ? m(
              PopupMenu,
              {
                trigger: m(
                  Anchor,
                  {
                    icon: 'chevron_right',
                  },
                  'Dependencies',
                ),
                position: PopupPosition.Right,
              },
              plugin.desc.dependencies.map((p) => m(MenuItem, {label: p.id})),
            )
          : m('span'),
        m(
          ButtonBar,
          plugin.enableFlag.isOverridden() &&
            m(Button, {
              icon: 'restore',
              title: 'Restore Default',
              onclick: () => plugin.enableFlag.reset(),
            }),
          renderPluginFlagControl(plugin),
          plugin.enabled !== plugin.enableFlag.get() &&
            m(Button, {
              icon: 'refresh',
              label: 'Reload required',
              intent: Intent.Primary,
              onclick: () => location.reload(),
            }),
        ),
      ),
    );
  }
}

function renderPluginFlagControl(plugin: PluginWrapper) {
  if (!plugin.enableFlag.get()) {
    return m(Button, {
      label: 'Enable',
      onclick: () => plugin.enableFlag.set(true),
    });
  } else {
    return m(Button, {
      label: 'Enabled',
      intent: Intent.Primary,
      icon: 'check_circle',
      onclick: () => plugin.enableFlag.set(false),
    });
  }
}
