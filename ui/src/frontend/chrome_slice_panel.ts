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

import {Arg, Args, globals} from './globals';
import {Panel, PanelSize} from './panel';
import {verticalScrollToTrack} from './scroll_helper';

type RowContents = {
  kind: 'KVPair'; key: string; value: Arg;
}|{
  kind: 'TableHeader';
  header: string;
};

interface Row {
  indentLevel: number;
  index: number;
  contents: RowContents;
}

class TableBuilder {
  stack: number[] = [];
  rows: Row[] = [];
  maxIndent = 0;

  add(key: string, value: Arg) {
    this.rows.push(
        {indentLevel: 0, index: -1, contents: {kind: 'KVPair', key, value}});
  }

  build(record: any) {
    this._build(record, '');
  }

  _prepareRow(): [number, number] {
    const level = this.stack.length;
    let index = -1;
    if (level > 0) {
      index = this.stack[level - 1];
      if (index !== -1) {
        this.stack[level - 1] = -1;
      }
    }
    this.maxIndent = Math.max(this.maxIndent, level);
    return [level, index];
  }

  _build(record: any, prefix: string) {
    if (typeof record === 'string') {
      const row = this._prepareRow();
      this.rows.push({
        indentLevel: row[0],
        index: row[1],
        contents: {kind: 'KVPair', key: prefix, value: record}
      });
    } else if (Array.isArray(record)) {
      const row = this._prepareRow();
      this.rows.push({
        indentLevel: row[0],
        index: row[1],
        contents: {kind: 'TableHeader', header: prefix}
      });

      this.stack.push(-1);

      for (let i = 0; i < record.length; i++) {
        this.stack[this.stack.length - 1] = i;
        this._build(record[i], '');
      }

      this.stack.pop();
    } else {
      for (const [key, value] of Object.entries(record)) {
        const newPrefix = (prefix === '') ? key : prefix + '.' + key;
        this._build(value, newPrefix);
      }
    }
  }
}

export class ChromeSliceDetailsPanel extends Panel {
  view() {
    const sliceInfo = globals.sliceDetails;
    if (sliceInfo.ts !== undefined && sliceInfo.dur !== undefined &&
        sliceInfo.name !== undefined) {
      const builder = new TableBuilder();
      builder.add('Name', sliceInfo.name);
      builder.add(
          'Category',
          !sliceInfo.category || sliceInfo.category === '[NULL]' ?
              'N/A' :
              sliceInfo.category);
      builder.add('Start time', timeToCode(sliceInfo.ts));
      builder.add(
          'Duration',
          toNs(sliceInfo.dur) === -1 ? '-1 (Did not end)' :
                                       timeToCode(sliceInfo.dur));
      if (sliceInfo.description) {
        this.getDescription(sliceInfo.description, builder);
      }
      if (sliceInfo.args) {
        this.getArgs(sliceInfo.args, builder);
      }
      return m(
          '.details-panel',
          m('.details-panel-heading', m('h2', `Slice Details`)),
          m('.details-table', this.renderBuilder(builder)));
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

    const start = segment.indexOf('[');
    return [
      segment.substring(0, start),
      Math.floor(Number(segment.substring(start + 2, segment.length - 1)))
    ];
  }

  fillObject(object: any, path: string[], value: string) {
    let current = object;
    console.log(path);
    for (let i = 0; i < path.length - 1; i++) {
      const [part, index] = this.parsePathSegment(path[i]);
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

  getArgs(args: Args, builder: TableBuilder) {
    if (!args || args.size === 0) return;
    const object = {};
    for (const [key, value] of args) {
      if (typeof value === 'string') {
        this.fillObject(object, key.split('.'), value);
      } else {
        builder.add(key, value);
      }
    }
    builder.build(object);
  }

  renderBuilder(builder: TableBuilder): m.Vnode {
    const structuredRows: m.Vnode[] = [];
    const keyColumnCount = builder.maxIndent + 1;
    for (const row of builder.rows) {
      const renderedRow: m.Vnode[] = [];
      let indent = row.indentLevel;
      if (row.index !== -1) {
        indent--;
      }

      if (indent > 0) {
        renderedRow.push(m('td', {colspan: indent}));
      }
      if (row.index !== -1) {
        renderedRow.push(m('td', {class: 'array-index'}, `[${row.index}]`));
      }
      if (row.contents.kind === 'TableHeader') {
        renderedRow.push(
            m('th',
              {colspan: keyColumnCount + 1 - row.indentLevel},
              row.contents.header));
      } else {
        renderedRow.push(
            m('th',
              {colspan: keyColumnCount - row.indentLevel},
              row.contents.key));
        const value = row.contents.value;
        if (typeof value === 'string') {
          renderedRow.push(m('td', value));
        } else {
          // Types are not propagated into callback for some reason
          const sliceId = value.sliceId;
          const trackId = value.trackId;
          renderedRow.push(
              m('td',
                m('i.material-icons.grey',
                  {
                    onclick: () => {
                      globals.makeSelection(Actions.selectChromeSlice(
                          {id: sliceId, trackId, table: 'slice'}));
                      // Ideally we want to have a callback to
                      // findCurrentSelection after this selection has been
                      // made. Here we do not have the info for horizontally
                      // scrolling to ts.
                      verticalScrollToTrack(trackId, true);
                    },
                    title: 'Go to destination slice'
                  },
                  'call_made')));
        }
      }

      structuredRows.push(m('tr', renderedRow));
    }

    return m('table', structuredRows);
  }

  getDescription(description: Map<string, string>, builder: TableBuilder) {
    if (!description) return;
    for (const [key, value] of description) {
      builder.add(key, value);
    }
  }
}
