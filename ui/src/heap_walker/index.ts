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

import * as m from 'mithril';

import {Engine} from '../common/engine';
import {
  RawQueryResult,
  rawQueryResultIter
} from '../common/protos';
import {
  createWasmEngine,
  destroyWasmEngine,
  warmupWasmEngine,
  WasmEngineProxy
} from '../common/wasm_engine_proxy';

const kEngineId = 'engine';
const kSliceSize = 1024 * 1024;

let already_read = 0;
let all_rows  : (number | string)[][] = [];

interface OnReadSlice {
  (blob: Blob, end: number, slice: ArrayBuffer): void;
}

function readSlice(
    blob: Blob, start: number, end: number, callback: OnReadSlice) {
  const slice = blob.slice(start, end);
  const reader = new FileReader();
  reader.onerror = e => {
    console.error(e);
  };
  reader.onloadend = _ => {
    callback(blob, end, reader.result as ArrayBuffer);
  };
  reader.readAsArrayBuffer(slice);
}

function rows(result: RawQueryResult): Array<Array<number|string>> {
  const rows: Array<Array<number|string>> = [];

  for (const value of rawQueryResultIter(result)) {
    rows.push(Object.values(value));
  }
  return rows;
}


// State machine controller for the UI.
type Input = NewFile|NewQuery|MoreData|QuerySuccess|QueryFailure;

interface NewFile {
  kind: 'NewFile';
  file: File;
}

interface MoreData {
  kind: 'MoreData';
  end: number;
  source: Blob;
  buffer: ArrayBuffer;
}

interface NewQuery {
  kind: 'NewQuery';
  query: string;
  elem: HTMLElement;
}

interface QuerySuccess {
  kind: 'QuerySuccess';
  elem: HTMLElement;
  result: RawQueryResult;
}

interface QueryFailure {
  kind: 'QueryFailure';
  elem: HTMLElement;
  error: string;
}

class QueryController {
  engine: Engine|undefined;
  file: File|undefined;
  state: 'initial'|'loading'|'ready';
  root: HTMLElement;

  constructor() {
    this.state = 'initial';
    this.root = <HTMLElement>document.querySelector('#root');
    if (!this.root) throw new Error('Could not find element root');
  }

  onInput(input: Input) {
    // tslint:disable-next-line no-any
    const f = (this as any)[`${this.state}On${input.kind}`];
    if (f === undefined) {
      throw new Error(`No edge for input '${input.kind}' in '${this.state}'`);
    }
    f.call(this, input);
  }

  initialOnNewFile(input: NewFile) {
    this.state = 'loading';
    if (this.engine) {
      destroyWasmEngine(kEngineId);
    }
    this.engine = new WasmEngineProxy('engine', createWasmEngine(kEngineId));

    this.file = input.file;
    this.readNextSlice(0);
  }

  onReady() {
    this.onInput({
      kind: 'NewQuery',
      query:
          'select id, type_name, self_size, root_type, "", reference_set_id, retained_size, unique_retained_size from heap_graph_object where reachable = 1 order by unique_retained_size desc limit 1000 offset ' + already_read,
      elem: this.root,
    });
  }

  loadingOnMoreData(input: MoreData) {
    if (input.source !== this.file) return;
    this.engine!.parse(new Uint8Array(input.buffer));
    if (input.end === this.file.size) {
      this.engine!.notifyEof();
      this.state = 'ready';
      this.onReady();
    } else {
      this.readNextSlice(input.end);
    }
  }

  readyOnNewQuery(input: NewQuery) {
    this.engine!.query(input.query)
        .then(result => {
          if (result.error) {
            this.onInput({
              kind: 'QueryFailure',
              elem: input.elem,
              error: result.error,
            });
          } else {
            this.onInput({
              kind: 'QuerySuccess',
              elem: input.elem,
              result: result,
            });
          }
        })
        .catch(error => {
          this.onInput({
            kind: 'QueryFailure',
            elem: input.elem,
            error: error,
          });
        });
  }

  readyOnQuerySuccess(input: QuerySuccess) {
      let my_rows = rows(input.result);
      if (input.elem === this.root) {
        already_read += my_rows.length;
        all_rows = all_rows.concat(my_rows);
        my_rows = all_rows;
      }
    m.render(
        input.elem,
        m(
            'ul',
            my_rows.map(r => {
              const clickhandler = {
                onclick: (e: Event) => {
                  var parent_elem = <HTMLElement>e.currentTarget;
                  if (!parent_elem) throw new Error('Could not find target');
                  var elem = <HTMLElement>parent_elem.getElementsByClassName(
                      'children')[0];
                  if (elem.innerText === '') {
                    m.render(elem, '...');
                    console.log(r);
                    this.onInput({
                      kind: 'NewQuery',
                      query:
                          'select o.id, o.type_name, o.self_size, o.root_type, r.field_name, o.reference_set_id, o.retained_size, o.unique_retained_size from heap_graph_object o join heap_graph_reference r on o.id = r.owned_id where r.reference_set_id = ' +
                          r[5] + ' order by unique_retained_size desc',
                      elem: elem,
                    });
                  } else {
                    console.log('Hidden ' + elem.hidden);
                    elem.hidden = !elem.hidden;
                  }
                  e.stopPropagation();
                },
                class: 'parent',
              };
              var field_str = '';
              if (r[4]) {
                field_str = `${r[4]}: `;
              }
              var root_str = '';
              if (r[3] !== '[NULL]') {
                root_str = `${r[3]}`;
              }
              const hex_addr = r[0].toString(16);
              const obj_str =
                  m('span', {class: "obj"},
                    m('i', field_str),
                    m('b', r[1]),
                    m('span', ' @ 0x', hex_addr),
                    m('br'),
                    m('span', `${r[2]} self bytes (${r[6]} retained, ${r[7]} unique retained)`),
                    m('i', ` ${root_str}`));
              return m(
                  'li',
                  m('span',
                    clickhandler,
                    obj_str,
                    m('div', {class: 'children', hidden: false})));
            }),
            ));
  }

  readyOnQueryFailure(input: QueryFailure) {
    var error = document.querySelector('#error');
    if (!error) throw new Error('Could not find element');
    m.render(error, m('span', 'Failed to query: ' + input.error));
  }

  readNextSlice(start: number) {
    const end = Math.min(this.file!.size, start + kSliceSize);
    readSlice(this.file!, start, end, (source, end, buffer) => {
      this.onInput({
        kind: 'MoreData',
        end,
        source,
        buffer,
      });
    });
  }
}

function main() {
  warmupWasmEngine();
  const root = document.querySelector('#control');
  if (!root) throw new Error('Could not find root element');
  var controller = new QueryController();
  m.render(root, [
    m('input[type=file]', {
      onchange: (e: Event) => {
        if (!(e.target instanceof HTMLInputElement)) return;
        if (!e.target.files) return;
        if (!e.target.files[0]) return;
        const file = e.target.files[0];
        controller.onInput({
          kind: 'NewFile',
          file,
        });
      },
    }),
  ]);
  const more = document.querySelector('#more');
  if (!more) throw new Error('Could not find more element');
  (<HTMLElement>more).onclick = controller.onReady.bind(controller);
}

main();
