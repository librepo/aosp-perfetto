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

type ArgsTree = Map<string, ArgsTree>|ArgsTree[]|string;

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

  build(record: ArgsTree) {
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

  _build(record: ArgsTree, prefix: string) {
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
    } else if (record instanceof Map) {
      record.forEach((value, key) => {
        const newPrefix = (prefix === '') ? key : prefix + '.' + key;
        this._build(value, newPrefix);
      });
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

    const indexStart = segment.indexOf('[');
    const indexString = segment.substring(indexStart + 1, segment.length - 1);
    return [segment.substring(0, indexStart), Math.floor(Number(indexString))];
  }

  getOrCreate(object: Map<string, ArgsTree>, key: string):
      Map<string, ArgsTree> {
    let value = object.get(key);
    if (value !== undefined && value instanceof Map) {
      return value;
    } else if (value !== undefined) {
      // There is a value, but it's not a map - something wrong with the key set
      throw new Error('inconsistent keys');
    }

    value = new Map<string, ArgsTree>();
    object.set(key, value);
    return value;
  }

  getOrCreateArray(object: Map<string, ArgsTree>, key: string): ArgsTree[] {
    let value = object.get(key);
    if (value !== undefined && Array.isArray(value)) {
      return value;
    } else if (value !== undefined) {
      // There is a value, but it's not an array - something wrong with the key
      // set
      throw new Error('inconsistent keys');
    }

    value = [];
    object.set(key, value);
    return value;
  }

  getOrCreateMap(array: ArgsTree[], index: number): Map<string, ArgsTree> {
    let value = array[index];
    if (value !== undefined && value instanceof Map) {
      return value;
    } else if (value !== undefined) {
      // There is a value, but it's not a map - something wrong with the key set
      throw new Error('inconsistent keys');
    }

    value = new Map<string, ArgsTree>();
    array[index] = value;
    return value;
  }

  fillObject(object: Map<string, ArgsTree>, path: string[], value: string) {
    let current = object;
    for (let i = 0; i < path.length - 1; i++) {
      const [part, index] = this.parsePathSegment(path[i]);
      if (index !== undefined) {
        const array = this.getOrCreateArray(current, part);
        current = this.getOrCreateMap(array, index);
      } else {
        current = this.getOrCreate(current, part);
      }
    }

    const [part, index] = this.parsePathSegment(path[path.length - 1]);
    if (index !== undefined) {
      const array = this.getOrCreateArray(current, part);
      array[index] = value;
    } else {
      current.set(part, value);
    }
  }

  renderCanvas(_ctx: CanvasRenderingContext2D, _size: PanelSize) {}

  getArgs(args: Args, builder: TableBuilder) {
    if (!args || args.size === 0) return;
    const object: ArgsTree = new Map<string, ArgsTree>();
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
    const rows: m.Vnode[] = [];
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

      rows.push(m('tr', renderedRow));
    }

    return m('table', rows);
  }

  getDescription(description: Map<string, string>, builder: TableBuilder) {
    if (!description) return;
    for (const [key, value] of description) {
      builder.add(key, value);
    }
  }
}
