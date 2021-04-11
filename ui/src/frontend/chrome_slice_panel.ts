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

import {Actions} from '../common/actions';
import {timeToCode, toNs} from '../common/time';

import {Args, globals} from './globals';
import {Panel, PanelSize} from './panel';
import {verticalScrollToTrack} from './scroll_helper';

interface StackFrame {
  is_numbered: boolean;
  no: number;
  number_pushed: boolean;
}

class TableBuilder {
  stack: StackFrame[] = [];

  build(target: m.Vnode[], record: any) {
    this.stack.push({
      is_numbered: false,
      no: -1,
      number_pushed: true,
    });
    this._build(target, record, '');
  }

  _prepareRow(): m.Vnode[] {
    let record = this.stack[this.stack.length - 1];
    let result: m.Vnode[] = [];

    if (record.is_numbered) {
      if (record.number_pushed) {
        // Have already added a number for current repeated item, only need to
        // add an empty cell.
        result.push(m('td'));
      } else {
        // Add index of a current repeated item as a first cell.
        result.push(m('td', `${record.no}`));
        record.number_pushed = true;
      }
    }

    return result;
  }

  _build(target: m.Vnode[], record: any, prefix: string) {
    for (const [key, value] of Object.entries(record)) {
      let new_prefix = prefix + key + '.';
      if (Array.isArray(value)) {
        let row = this._prepareRow();
        row.push(m('td', {'colspan': 2}, prefix + key));

        let innerRows: m.Vnode[] = [];
        if (typeof value[0] === 'object') {
          let frame:
              StackFrame = {is_numbered: true, no: 0, number_pushed: false};
          this.stack.push(frame);

          for (let i = 0; i < value.length; i++) {
            frame.no = i;
            frame.number_pushed = false;

            this._build(innerRows, value[i], '');
          }

          this.stack.pop();
        }

        let row2 = this._prepareRow();
        row2.push(
            m('td', {'colspan': 2}, m('table.repeated-field', innerRows)));

        target.push(m('tr', row));
        target.push(m('tr', row2));
      } else if (typeof value === 'object') {
        this._build(target, value, new_prefix);
      } else {
        let row = this._prepareRow();
        row.push(m('td', prefix + key), m('td', value as string));
        target.push(m('tr', row));
      }
    }
  }

  _buildSimpleList() {
    // TODO: implement and use this function when repeated field is of a
    // primitive type, not a message
  }
}

export class ChromeSliceDetailsPanel extends Panel {
  view() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.ts !== undefined && sliceInfo.dur !== undefined &&
        sliceInfo.name !== undefined) {
      return m(
          '.details-panel',
          m('.details-panel-heading', m('h2', `Slice Details`)),
          m(
              '.details-table',
              m('table',
                m('tr', m('th', `Name`), m('td', `${sliceInfo.name}`)),
                m('tr',
                  m('th', `Category`),
                  m('td',
                    `${
                        sliceInfo.category === '[NULL]' ?
                            'N/A' :
                            sliceInfo.category}`)),
                m('tr',
                  m('th', `Start time`),
                  m('td', `${timeToCode(sliceInfo.ts)}`)),
                m('tr',
                  m('th', `Duration`),
                  m('td',
                    `${
                        toNs(sliceInfo.dur) === -1 ?
                            '-1 (Did not end)' :
                            timeToCode(sliceInfo.dur)}`)),
                this.getDescription(sliceInfo.description),
                this.getArgs(sliceInfo.args)),
              ));
    } else {
      return m(
          '.details-panel',
          m('.details-panel-heading',
            m(
                'h2',
                `Slice Details`,
                )));
    }
  }

  parsePathSegment(segment: string): [string, number?] {
    if (!segment.endsWith(']')) {
      return [segment, undefined];
    }

    let start = segment.indexOf('[');
    return [
      segment.substring(0, start),
      parseInt(segment.substring(start + 1, segment.length - 1))
    ];
  }

  fillObject(object: any, path: string[], value: string) {
    let current = object;
    console.log(path);
    for (let i = 0; i < path.length - 1; i++) {
      let [part, index] = this.parsePathSegment(path[i]);
      console.log(path[i], part, index);
      if (index !== undefined) {
        // Current path segment should point to an array
        if (!current[part]) {
          current[part] = [];
        }
        if (!current[part][index]) {
          current[part][index] = {};
        }

        current = current[part][index];
      } else {
        if (!current[part]) {
          current[part] = {};
        }
        current = current[part];
      }
    }

    // TODO: handle the case of last segment being repeated one
    current[path[path.length - 1]] = value;
  }

  renderCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize) {}

  getArgs(args?: Args): m.Vnode[] {
    if (!args || args.size === 0) return [];
    const result = [];
    let object = {};
    for (const [key, value] of args) {
      if (typeof value === 'string') {
        // result.push(m('tr', m('th', key), m('td', value)));
        this.fillObject(object, key.split('.'), value);
      } else {
        result.unshift(
            m('tr',
              m('th', key),
              m('td',
                m('i.material-icons.grey',
                  {
                    onclick: () => {
                      globals.makeSelection(Actions.selectChromeSlice({
                        id: value.sliceId,
                        trackId: value.trackId,
                        table: 'slice'
                      }));
                      // Ideally we want to have a callback to
                      // findCurrentSelection after this selection has been
                      // made. Here we do not have the info for horizontally
                      // scrolling to ts.
                      verticalScrollToTrack(value.trackId, true);
                    },
                    title: 'Go to destination slice'
                  },
                  'call_made'))));
      }
    }
    console.log(object);
    let builder = new TableBuilder();
    builder.build(result, object);
    return result;
  }

  getDescription(description?: Map<string, string>): m.Vnode[] {
    if (!description) return [];
    const result = [];
    for (const [key, value] of description) {
      result.push(m('tr', m('th', key), m('td', value)));
    }
    return result;
  }
}
