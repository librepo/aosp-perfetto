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

import {PopupMenuButton, PopupMenuItem} from './popup_menu';

// This file contains definitions of common types needed to display "arguments"
// (json-like nested values composed of lists, dicts and primitive values),
// as well as the code rendering it.
//
// These definitions allow reusability of rendering code between different
// implementations of bottom tabs, as well as composability (i.e. allowing one
// plugin to take existing data and modify / extend it).

type Button = {
  action: () => void;
  hoverText?: string;
  icon?: string;
}

type BasicValueParams = {
  leftButton?: Button;
  rightButton?: Button;
}

type ArgValueParams = {
  contextMenu?: PopupMenuItem[],
}

// Basic value which can be displayed in the details panel:
// either a string or a "go to button" with a comment.
type BasicValue = {
  kind: 'BASIC',
  value: string,
}&BasicValueParams&ArgValueParams;

// Helper function to create string BasicValue.
export function value(
    value: string, params?: BasicValueParams&ArgValueParams): BasicValue {
  return {
    kind: 'BASIC',
    value,
    ...params,
  };
}

export function maybeValue(
    v?: string, params?: BasicValueParams&ArgValueParams): BasicValue|null {
  if (!v) {
    return null;
  }
  return value(v, params);
}

export type ArgValue = (BasicValue|ArgsArray|ArgsDict);

// Helper type for defining an ordered dict: a pair of the name and
// the value.
type NamedArgValue = ArgValue&{
  name: string,
}

export type ArgsDict = {
  kind: 'ARGS_DICT',
  items: NamedArgValue[],
}&ArgValueParams;

export function argsDict(
    items: {[name: string]: ArgValue|null}, params?: ArgValueParams): ArgsDict {
  const result: NamedArgValue[] = [];
  for (const [name, value] of Object.entries(items)) {
    if (value !== null) {
      result.push({name, ...value});
    }
  }
  return {
    kind: 'ARGS_DICT',
    items: result,
    ...params,
  };
}

// Helper type for defining an array of args.
export type ArgsArray = {
  kind: 'ARGS_ARRAY', items: ArgValue[];
}&ArgValueParams;

export function argsArray(
    items: (ArgValue|null)[], params?: ArgValueParams): ArgsArray {
  return {
    kind: 'ARGS_ARRAY',
    items: items.filter((item: ArgValue|null) => item !== null) as ArgValue[],
    ...params,
  };
}

export function isArgsArray(value: ArgValue): value is ArgsArray {
  return value.kind === 'ARGS_ARRAY';
};

export function isArgsDict(value: ArgValue): value is ArgsDict {
  return value.kind === 'ARGS_DICT';
};

export function isBasicValue(value: ArgValue): value is BasicValue {
  return !isArgsArray(value) && !isArgsDict(value);
};

// Recursively render the given value and its children, returning a list of
// vnodes corresponding to the nodes of the table.
function*
    renderArgValue(name: string, value: ArgValue, depth: number):
        Generator<m.Child> {
  const row = [
    m('th',
      {
        style: `padding-left: ${15 * depth}px`,
      },
      name,
      value.contextMenu ? m(PopupMenuButton, {
        icon: 'arrow_drop_down',
        items: value.contextMenu,
      }) :
                          null),
  ];
  if (isArgsArray(value) || isArgsDict(value)) {
    yield m('tr', row);
    for (let i = 0; i < value.items.length; ++i) {
      const item = value.items[i];
      const name = (item as {name?: string}).name;
      if (name !== undefined) {
        yield* renderArgValue(name, item, depth + 1);
      } else {
        yield* renderArgValue(`[${i}]`, item, depth + 1);
      }
    }
    return;
  }
  const renderButton = (button?: Button) => {
    if (!button) {
      return null;
    }
    return m(
        'i.material-icons.grey',
        {
          onclick: button.action,
          title: button.hoverText,
        },
        button.icon ? button.icon : 'call_made');
  };
  if (value.kind === 'BASIC') {
    row.push(
        m('td',
          renderButton(value.leftButton),
          m('span', value.value),
          renderButton(value.rightButton)));
  }
  yield m('tr', row);
}

// Render a given DetailsSection into a vnode.
export function renderArgs(args: ArgsDict): m.Child {
  const rows: m.Child[] = [];
  for (const arg of args.items) {
    for (const vnode of renderArgValue(arg.name, arg, 0)) {
      rows.push(vnode);
    }
  }
  return m('table.auto-layout', rows);
}
