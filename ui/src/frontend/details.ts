import * as m from 'mithril';

import {Lazy} from '../base/lazy';
import {
  ArgsTree,
  ArgsTreeArray,
  ArgsTreeMap,
  isArgTreeArray,
  isArgTreeMap,
} from '../common/arg_types';
import {Engine} from '../common/engine';
import {getArgsFromSql as getArgsV1FromSql} from '../controller/args_parser';

import {PopupMenuButton, PopupMenuItem} from './popup_menu';

type StringValue = {
  kind: 'STRING'; value: string;
}

type GoToButton = {
  kind: 'GO_TO_BUTTON'; action: () => void;
  hoverText?: string; description: string;
};

// Basic value which can be displayed in the details panel:
// either a string or a "go to button" with a comment.
type BasicValue = StringValue|GoToButton;

// Helper function to create string BasicValue.
export function stringValue(value: string): StringValue {
  return {
    kind: 'STRING',
    value,
  };
}

export type ArgValue = BasicValue|ArgsArray|ArgsDict;

// Node in the details panel display tree: can be either a basic value
// or a list or an ordered dict.
//
type ArgsTreeNode = {
  value: ArgValue;
  contextMenu?: PopupMenuItem[];
};

// Helper type for defining an ordered dict: a pair of the name and
// the value.
type NamedArgsTreeNode = ArgsTreeNode&{
  name: string;
};

// Helper type for defining an array of args.
export type ArgsArray = {
  kind: 'ARGS_ARRAY'; items: ArgsTreeNode[];
};

export function argsArray(items: ArgValue[]): ArgsArray {
  return {
    kind: 'ARGS_ARRAY',
    items: items.map((item) => {
      return {
        value: item,
      };
    }),
  };
}

export type ArgsDict = {
  kind: 'ARGS_DICT'; items: NamedArgsTreeNode[];
};

export function argsDict(items: {[name: string]: ArgValue}): ArgsDict {
  const result: NamedArgsTreeNode[] = [];
  for (const [name, value] of Object.entries(items)) {
    result.push({name, value});
  }
  return {
    kind: 'ARGS_DICT',
    items: result,
  };
}

// FIXME
export function getArgsDictKey(args: ArgsDict, key: string): ArgValue|
    undefined {
  for (const item of args.items) {
    if (item.name === key) return item.value;
  }
  return undefined;
}

// FIXME
export function assertString(value: ArgValue): string {
  if (value.kind !== 'STRING') throw Error();
  return value.value;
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

// Building block of the details panel, containing a named list of arguments to
// display. It also optionally can have a subtitle.
export type DetailsSection = {
  title?: string; args: Lazy<ArgsDict>;
};

// Helper function to convert args the format provided by the parser.
// TODO(altimin): Merge this file with args_parser and remove this function once
// selection controller is gone.
function argsTreeMapToArgsV2(args: ArgsTreeMap): ArgsDict {
  const convertDict = (tree: ArgsTreeMap) => {
    const result: ArgsDict = argsDict({});
    for (const [key, value] of Object.entries(tree)) {
      result.items.push({name: key, value: convertValue(value)});
    }
    return result;
  };

  const convertArray = (array: ArgsTreeArray) => {
    const result: ArgsArray = argsArray([]);
    for (const value of array) {
      result.items.push({
        value: convertValue(value),
      });
    }
    return result;
  };

  const convertValue = (value: ArgsTree) => {
    if (isArgTreeArray(value)) {
      return convertArray(value);
    } else if (isArgTreeMap(value)) {
      return convertDict(value);
    } else {
      return stringValue(value);
    }
  };

  return convertDict(args);
}

// Given the |argSetId|, get the data from the trace processor and parse it.
export async function getArgsFromSql(
    engine: Engine, argSetId: number): Promise<ArgsDict> {
  return argsTreeMapToArgsV2(await getArgsV1FromSql(engine, argSetId));
}

// Recursively render the given value and its children, returning a list of
// vnodes corresponding to the nodes of the table.
function*
    renderArgValue(name: string, node: ArgsTreeNode, depth: number):
        Generator<m.Vnode<any, any>> {
  const row = [
    m('th',
      {
        style: `padding-left: ${15 * depth}px`,
      },
      name,
      node.contextMenu ? m(PopupMenuButton, {
        icon: 'arrow_drop_down',
        items: node.contextMenu,
      }) :
                         null),
  ];
  if (isArgsArray(node.value) || isArgsDict(node.value)) {
    yield m('tr', row);
    for (let i = 0; i < node.value.items.length; ++i) {
      const item = node.value.items[i];
      const name = (item as {name?: string}).name;
      if (name !== undefined) {
        yield* renderArgValue(name, item, depth + 1);
      } else {
        yield* renderArgValue(`[${i}]`, item, depth + 1);
      }
    }
  } else {
    if (node.value.kind === 'STRING') {
      row.push(m('td', node.value.value));
    } else {
      row.push(
          m('td',
            m('i.material-icons.grey',
              {
                onclick: node.value.action,
                title: node.value.hoverText,
              },
              'call_made'),
            node.value.description));
    }
  }
  yield m('tr', row);
}

// Render a given DetailsSection into a vnode.
export function renderDetails(
    details: DetailsSection,
    additionalClasses: string = ''): m.Vnode<any, any> {
  const rows: m.Vnode<any, any>[] = [];
  if (details.args.value) {
    for (const arg of details.args.value.items) {
      for (const vnode of renderArgValue(arg.name, arg, 0)) {
        rows.push(vnode);
      }
    }
  }
  return m(
      `div${additionalClasses}`,
      details.title ? m('h3', details.title) : null,
      details.args.ready() ? m('table.auto-layout', rows) : m('i', 'Loading'),
  );
}
