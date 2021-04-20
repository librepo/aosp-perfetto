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
import { values } from 'puppeteer/DeviceDescriptors';

import {Actions} from '../common/actions';
import {timeToCode, toNs} from '../common/time';

import {Args, globals} from './globals';
import {Panel, PanelSize} from './panel';
import {verticalScrollToTrack} from './scroll_helper';

type RowContents = {
  kind: 'KVPair';
  key: string;
  value: string;
} | {
  kind: 'TableHeader';
  header: string;
}

interface Row {
  indent_level: number;
  index: number;
  contents: RowContents;
}

class TableBuilder {
  stack: number[] = [];
  rows: Row[] = [];
  max_indent: number = 0;

  build(record: any) {
    this._build(record, '');
  }

  _prepareRow(): [number, number] {
    let level = this.stack.length;
    let index = -1;
    if (level > 0) {
      index = this.stack[level - 1];
      if (index !== -1) {
        this.stack[level - 1] = -1;
      }
    }
    this.max_indent = Math.max(this.max_indent, level);
    return [level, index];
  }

  _build(record: any, prefix: string) {
    if (typeof record === "string") {
      let row = this._prepareRow();
      this.rows.push({
        indent_level: row[0],
        index: row[1],
        contents: {
          kind: 'KVPair',
          key: prefix,
          value: record
        }
      })
    }
    else if (Array.isArray(record)) {
      let row = this._prepareRow();
      this.rows.push({
        indent_level: row[0],
        index: row[1],
        contents: {
          kind: 'TableHeader',
          header: prefix
        }
      });

      this.stack.push(-1);

      for (let i = 0; i < record.length; i++) {
        this.stack[this.stack.length - 1] = i;
        this._build(record[i], '');
      }

      this.stack.pop();
    }
    else {
      for (const [key, value] of Object.entries(record)) {
        let new_prefix = (prefix === "") ? key : prefix + "." + key;
        this._build(value, new_prefix);
      }
    }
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
                m('tr.highlight',
                  m('th', `Name`),
                  m('td', `${sliceInfo.name}`)),
                m('tr.highlight',
                  m('th', `Category`),
                  m('td',
                    `${
                        sliceInfo.category === '[NULL]' ?
                            'N/A' :
                            sliceInfo.category}`)),
                m('tr.highlight',
                  m('th', `Start time`),
                  m('td', `${timeToCode(sliceInfo.ts)}`)),
                m('tr.highlight',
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
            m('tr.highlight',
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
    builder.build(object);

    let structured_rows: m.Vnode[] = [];
    let key_columns = builder.max_indent + 1;
    for (let row of builder.rows) {
      let rendered_row: m.Vnode[] = [];
      let indent = row.indent_level;
      if (row.index !== -1) {
        indent--;
      }

      if (indent > 0) {
        rendered_row.push(m("td", {colspan: indent}));
      }
      if (row.index !== -1) {
        rendered_row.push(m("td", {class: 'array-index'}, `[${row.index}]`));
      }
      if (row.contents.kind == "TableHeader") {
        rendered_row.push(m("td", {colspan: key_columns + 1 - row.indent_level}, row.contents.header));
      }
      else {
        rendered_row.push(m("td", {colspan: key_columns - row.indent_level}, row.contents.key));
        rendered_row.push(m("td", row.contents.value));
      }
      
      structured_rows.push(m("tr", rendered_row));
    }

    result.push(m("tr", m("td", {colspan: 2}, m("table", structured_rows))));

    console.log(builder.rows);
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
