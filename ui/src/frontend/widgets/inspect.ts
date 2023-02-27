// Copyright (C) 2023 The Android Open Source Project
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

function row(name: string, indent: number, ...vnode: m.ChildArray) {
  if (vnode === undefined) {
    return undefined;
  }
  return m(
      'tr',
      m('th', m('span', {style: {marginLeft: `${indent * 10}px`}}, name)),
      m('td', vnode),
  );
}

function isVnode(node: any): node is m.Vnode<any, any> {
  // This test is my no means conclusive, but if the object has these keys we
  // can be pretty sure it's a vnode
  return ('tag' in node && 'dom' in node);
}

export type Inspectable = m.Child|Inspectable[]|{[key: string]: Inspectable};

function renderTree(
    node: Inspectable, key?: string, indent: number = -1): m.Children {
  if (Array.isArray(node)) {
    const nodes = node.map((value: any, index: number) => {
      return renderTree(value, `[${index}]`, indent + 1);
    });
    return [key && row(key, indent, ''), ...nodes];
  } else if (typeof node === 'object' && !isVnode(node)) {
    // Recurse into objects as long as they're not vnodes
    const nodes = [];
    for (const key in node) {
      if (Object.prototype.hasOwnProperty.call(node, key)) {
        nodes.push(renderTree(node[key], key, indent + 1));
      }
    }
    return [key && row(key, indent, ''), ...nodes];
  } else {
    return row(key || 'value', indent, node);
  }
}

interface InspectAttrs {
  source: Inspectable;
}

// Reflective table generated from an arbitrary table

export class Inspect implements m.ClassComponent<InspectAttrs> {
  view({attrs: {source}}: m.CVnode<InspectAttrs>) {
    return m('table', renderTree(source));
  }
}
