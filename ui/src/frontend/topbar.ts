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

import {
  blockCommonTextInputKeys,
  findRef,
  isOrContains,
} from '../base/dom_utils';
import {Actions} from '../common/actions';
import {OmniboxMode} from '../common/state';
import {raf} from '../core/raf_scheduler';
import {VERSION} from '../gen/perfetto_version';
import {Command} from '../public';

import {classNames} from './classnames';
import {globals} from './globals';
import {runQueryInNewTab} from './query_result_tab';
import {executeSearch} from './search_handler';
import {taskTracker} from './task_tracker';
import {EmptyState} from './widgets/empty_state';
import {Icon} from './widgets/icon';
import {Popup} from './widgets/popup';

const PLACEHOLDER = {
  'SEARCH': 'Search',
  'QUERY': 'e.g. select * from sched left join thread using(utid) limit 10',
  'COMMAND': 'Start typing a command..',
};

export const DISMISSED_PANNING_HINT_KEY = 'dismissedPanningHint';

interface CmdAttrs {
  title: string;
  subtitle: string;
  highlighted?: boolean;
  icon?: string;
  [htmlAttrs: string]: any;
}

class Cmd implements m.ClassComponent<CmdAttrs> {
  view({attrs}: m.Vnode<CmdAttrs, this>): void|m.Children {
    const {title, subtitle, icon, highlighted = false, ...htmlAttrs} = attrs;
    return m(
        'section.pf-cmd',
        {
          class: classNames(highlighted && 'pf-highlighted'),
          ...htmlAttrs,
        },
        m('h1', title),
        m('h2', subtitle),
        m(Icon, {className: 'pf-right-icon', icon: icon ?? 'play_arrow'}),
    );
  }
}

class CommandPalette implements m.ClassComponent {
  private popupElement?: HTMLElement;
  private dom?: Element;
  private highlightedCommandIndex = 0;
  private matchingCommands: Command[] = [];
  private searchTerm: string = '';

  view(_vnode: m.Vnode): m.Children {
    return m(
        Popup,
        {
          isOpen: true,
          trigger: this.renderOmnibox(),
          className: 'pf-popup-padded',
          onPopupMount: (dom: HTMLElement) => this.popupElement = dom,
          onPopupUnMount: (_dom: HTMLElement) => this.popupElement = undefined,
        },
        m(
            '.pf-cmd-container',
            this.renderCommandDropdown(),
            ));
  }

  private renderOmnibox(): m.Vnode<any, any> {
    return m(
        '.omnibox.command-mode',
        m('input[ref=omnibox]', {
          placeholder: 'Start typing a command...',
          value: this.searchTerm,
          onkeydown: (e: KeyboardEvent) => {
            blockCommonTextInputKeys(e);
            const txt = (e.target as HTMLInputElement);
            if (txt.value === '') {
              if (e.key === 'Backspace') {
                e.preventDefault();
                globals.dispatch(Actions.setOmniboxMode({mode: 'SEARCH'}));
              }
            }
            if (e.key === 'ArrowDown') {
              this.selectNextCommand();
            } else if (e.key === 'ArrowUp') {
              this.selectPreviousCommand();
            } else if (e.key === 'Enter') {
              globals.dispatchMultiple([
                Actions.setOmniboxMode({mode: 'SEARCH'}),
              ]);
              const cmd = this.matchingCommands[this.highlightedCommandIndex];
              if (cmd) {
                globals.commandManager.runCommand(cmd.id);
              }
              this.highlightedCommandIndex = 0;
            }
          },
          oninput: (e: InputEvent) => {
            this.highlightedCommandIndex = 0;
            const txt = (e.target as HTMLInputElement);
            this.searchTerm = txt.value;
            raf.scheduleFullRedraw();
          },
        }),
    );
  }

  private renderCommandDropdown(): m.Children {
    const cmdMngr = globals.commandManager;
    this.matchingCommands = cmdMngr.fuzzyFilterCommands(this.searchTerm);
    if (this.matchingCommands.length === 0) {
      return m(EmptyState, {header: 'No matching commands'});
    } else {
      return this.matchingCommands.map((cmd, index) => {
        return m(Cmd, {
          title: cmd.name,
          subtitle: cmd.id,
          highlighted: index === this.highlightedCommandIndex,
          onclick: () => {
            globals.dispatchMultiple([
              Actions.setOmniboxMode({mode: 'SEARCH'}),
              Actions.setOmniboxText({text: ''}),
            ]);
            this.highlightedCommandIndex = 0;
            globals.commandManager.runCommand(cmd.id);
          },
        });
      });
    }
  }

  private onMouseDown = (e: MouseEvent) => {
    // Don't close if the click was within ourselves or our popup.
    if (e.target instanceof Node) {
      if (this.popupElement && isOrContains(this.popupElement, e.target)) {
        return;
      }
      if (this.dom && isOrContains(this.dom, e.target)) return;
    }
    globals.dispatch(Actions.setOmniboxMode({mode: 'SEARCH'}));
  };

  oncreate(vnode: m.VnodeDOM<{}, this>) {
    this.dom = vnode.dom;
    document.addEventListener('mousedown', this.onMouseDown);
  }

  onupdate(vnode: m.VnodeDOM<{}, this>) {
    this.dom = vnode.dom;
  }

  onremove(_vnode: m.VnodeDOM<{}, this>) {
    document.removeEventListener('mousedown', this.onMouseDown);
    this.dom = undefined;
  }

  private selectPreviousCommand() {
    this.highlightedCommandIndex = Math.max(0, --this.highlightedCommandIndex);
    raf.scheduleFullRedraw();
  }

  private selectNextCommand() {
    const max = this.matchingCommands.length - 1;
    this.highlightedCommandIndex =
        Math.min(max, ++this.highlightedCommandIndex);
    raf.scheduleFullRedraw();
  }
}

class Omnibox implements m.ClassComponent {
  private oldMode: OmniboxMode = 'SEARCH';

  view() {
    const msgTTL = globals.state.status.timestamp + 1 - Date.now() / 1e3;
    const engineIsBusy =
        globals.state.engine !== undefined && !globals.state.engine.ready;

    if (msgTTL > 0 || engineIsBusy) {
      setTimeout(() => raf.scheduleFullRedraw(), msgTTL * 1000);
      return m(
          `.omnibox.message-mode`,
          m(`input[placeholder=${
                globals.state.status.msg}][readonly][ref=omnibox]`,
            {
              value: '',
            }));
    }
    return this.renderOmnibox();
  }

  private onKeyDown = (e: KeyboardEvent) => {
    // Revert when escape key pressed.
    if (e.key === 'Escape') {
      const mode = globals.state.omniboxState.mode;
      if (mode === 'COMMAND') {
        // In command mode, revert to search mode
        globals.dispatchMultiple([
          Actions.setOmniboxMode({mode: 'SEARCH'}),
        ]);
      } else if (mode === 'QUERY') {
        // In query mode, revert to search mode
        globals.dispatchMultiple([
          Actions.setOmniboxMode({mode: 'SEARCH'}),
          Actions.setOmniboxText({text: ''}),
        ]);
      } else if (mode === 'SEARCH') {
        // In search mode, just clear the search term
        globals.dispatchMultiple([
          Actions.setOmniboxText({
            text: '',
          }),
        ]);
      }
    }
  };

  onremove(_vnode: m.VnodeDOM<{}, this>) {
    document.removeEventListener('keydown', this.onKeyDown);
  }

  oncreate(vnode: m.VnodeDOM<{}, this>) {
    this.focusOnModeChange(vnode.dom);
    document.addEventListener('keydown', this.onKeyDown);
  }

  onupdate(vnode: m.VnodeDOM<{}, this>) {
    this.focusOnModeChange(vnode.dom);
  }

  private focusOnModeChange(dom: Element) {
    const mode = globals.state.omniboxState.mode;
    if (mode != this.oldMode) {
      this.oldMode = mode;
      const omnibox = findRef(dom, 'omnibox');
      if (omnibox && omnibox instanceof HTMLElement) {
        omnibox.focus();
      }
    }
  }

  private renderOmnibox(): m.Vnode<any, any> {
    const mode = globals.state.omniboxState.mode;
    if (mode === 'QUERY') {
      return m(
          '.omnibox.query-mode',
          m('input[ref=omnibox]', {
            placeholder: PLACEHOLDER[mode],
            value: globals.state.omniboxState.omnibox,
            onkeydown: (e: KeyboardEvent) => {
              blockCommonTextInputKeys(e);
              const txt = (e.target as HTMLInputElement);
              if (txt.value === '') {
                if (e.key === 'Backspace') {
                  e.preventDefault();
                  globals.dispatch(Actions.setOmniboxMode({mode: 'SEARCH'}));
                }
              }
              if (e.key === 'Enter') {
                const openInPinnedTab = e.metaKey || e.ctrlKey;
                runQueryInNewTab(
                    txt.value,
                    openInPinnedTab ? 'Pinned query' : 'Omnibox query',
                    openInPinnedTab ? undefined : 'omnibox_query',
                );
              }
            },
            oninput: (e: InputEvent) => {
              const txt = (e.target as HTMLInputElement);
              globals.dispatch(Actions.setOmniboxText({text: txt.value}));
            },
          }),
      );
    } else if (mode === 'COMMAND') {
      return m(CommandPalette);
    } else {
      const displayStepThrough = globals.state.omniboxState.omnibox.length >= 4;
      return m(
          '.omnibox',
          m('input[ref=omnibox]', {
            placeholder: PLACEHOLDER[mode],
            value: globals.state.omniboxState.omnibox,
            onkeydown: (e: KeyboardEvent) => {
              blockCommonTextInputKeys(e);
              const txt = (e.target as HTMLInputElement);
              if (txt.value === '') {
                if (e.key === '>') {
                  e.preventDefault();
                  globals.dispatch(Actions.setOmniboxMode({mode: 'COMMAND'}));
                } else if (e.key === ':') {
                  e.preventDefault();
                  globals.dispatch(Actions.setOmniboxMode({mode: 'QUERY'}));
                }
              }
              if (e.key === 'Enter') {
                txt.blur();
              }
            },
            oninput: (e: InputEvent) => {
              const txt = (e.target as HTMLInputElement);
              globals.dispatchMultiple([
                Actions.setOmniboxText({text: txt.value}),
                Actions.setSearchIndex({index: -1}),
              ]);
            },
          }),
          displayStepThrough &&
              m('.stepthrough',
                m('.current',
                  `${
                      globals.currentSearchResults.totalResults === 0 ?
                          '0 / 0' :
                          `${globals.state.searchIndex + 1} / ${
                              globals.currentSearchResults.totalResults}`}`),
                m('button',
                  {
                    onclick: () => {
                      executeSearch(true /* reverse direction */);
                    },
                  },
                  m('i.material-icons.left', 'keyboard_arrow_left')),
                m('button',
                  {
                    onclick: () => {
                      executeSearch();
                    },
                  },
                  m('i.material-icons.right', 'keyboard_arrow_right'))),
      );
    }
  }
}

class Progress implements m.ClassComponent {
  view(_vnode: m.Vnode): m.Children {
    const classes = classNames(this.isLoading() && 'progress-anim');
    return m('.progress', {class: classes});
  }

  private isLoading(): boolean {
    const engine = globals.getCurrentEngine();
    return (
        (engine && !engine.ready) || globals.numQueuedQueries > 0 ||
        taskTracker.hasPendingTasks());
  }
}


class NewVersionNotification implements m.ClassComponent {
  view() {
    return m(
        '.new-version-toast',
        `Updated to ${VERSION} and ready for offline use!`,
        m('button.notification-btn.preferred',
          {
            onclick: () => {
              globals.frontendLocalState.newVersionAvailable = false;
              raf.scheduleFullRedraw();
            },
          },
          'Dismiss'),
    );
  }
}


class HelpPanningNotification implements m.ClassComponent {
  view() {
    const dismissed = localStorage.getItem(DISMISSED_PANNING_HINT_KEY);
    // Do not show the help notification in embedded mode because local storage
    // does not persist for iFrames. The host is responsible for communicating
    // to users that they can press '?' for help.
    if (globals.embeddedMode || dismissed === 'true' ||
        !globals.frontendLocalState.showPanningHint) {
      return;
    }
    return m(
        '.helpful-hint',
        m('.hint-text',
          'Are you trying to pan? Use the WASD keys or hold shift to click ' +
              'and drag. Press \'?\' for more help.'),
        m('button.hint-dismiss-button',
          {
            onclick: () => {
              globals.frontendLocalState.showPanningHint = false;
              localStorage.setItem(DISMISSED_PANNING_HINT_KEY, 'true');
              raf.scheduleFullRedraw();
            },
          },
          'Dismiss'),
    );
  }
}

class TraceErrorIcon implements m.ClassComponent {
  view() {
    if (globals.embeddedMode) return;

    const mode = globals.state.omniboxState.mode;

    const errors = globals.traceErrors;
    if (!errors && !globals.metricError || mode === 'QUERY') return;
    const message = errors ? `${errors} import or data loss errors detected.` :
                             `Metric error detected.`;
    return m(
        'a.error',
        {href: '#!/info'},
        m('i.material-icons',
          {
            title: message + ` Click for more info.`,
          },
          'announcement'));
  }
}

export class Topbar implements m.ClassComponent {
  view() {
    return m(
        '.topbar',
        {class: globals.state.sidebarVisible ? '' : 'hide-sidebar'},
        globals.frontendLocalState.newVersionAvailable ?
            m(NewVersionNotification) :
            m(Omnibox),
        m(Progress),
        m(HelpPanningNotification),
        m(TraceErrorIcon));
  }
}
