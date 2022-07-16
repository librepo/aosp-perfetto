import * as m from 'mithril';
import { ArgsTree, ArgsTreeArray, ArgsTreeMap, isArgTreeArray, isArgTreeMap } from '../common/arg_types';

import { PopupMenuButton, PopupMenuItem } from "./popup_menu";

type BasicValue = string | {
  kind: 'GO_TO_BUTTON';
  action: () => void;
  hoverText?: string;
  description: string;
};

type ArgValue = {
  value: BasicValue | ArgValue[] | NamedArgValue[];
  popupMenuItems?: PopupMenuItem[];
}

type NamedArgValue = ArgValue & {
  name: string;
}

export type Args = NamedArgValue[];

export type DetailsBlock = {
  title?: string;
  foldingTag?: string;
  args: Args;
}

export function argsTreeMapToArgsV2(args: ArgsTreeMap): Args {
  const convertDict = (tree: ArgsTreeMap) => {
    const result: Args = [];
    for (const [key, value] of Object.entries(tree)) {
      result.push({
        name: key,
        value: convertValue(value),
      });
    }
    return result;
  };

  const convertArray = (array: ArgsTreeArray) => {
    const result: ArgValue[] = [];
    for (const value of array) {
      result.push({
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
      return value;
    }
  };
  
  return convertDict(args);
}

function renderArg(name: string, value: ArgValue, result: m.Vnode<any,any>[], depth: number) {
  const row = [ m('th', {
    style: `padding-left: ${15 * depth}px`,
  }, name, value.popupMenuItems ? m(PopupMenuButton, {
    icon: 'arrow_drop_down',
    items: value.popupMenuItems,
  }) : null),
  ];
  if (Array.isArray(value.value)) {
    result.push(m('tr', row));
    for (let i = 0; i < value.value.length; ++i) {
      const item = value.value[i];
      const name = (item as {name?: string}).name;
      if (name !== undefined) {
        renderArg(name, item, result, depth+1);
      } else {
        renderArg(`[${i}]`, item, result, depth+1);
      }
    }
  } else {
    if (typeof value.value === "string") {
      row.push(m('td', value.value));
    } else if (value.value === undefined) {
      throw Error('...');
    } else {
      row.push(m('td', 
        m('i.material-icons.grey', {
          onclick: value.value.action,
          title: value.value.hoverText,
        },
        'call_made'),
        value.value.description));
    }
    result.push(m('tr', row));
  }
}

export function renderDetails(details: DetailsBlock, additionalClasses: string=''): m.Vnode<any,any> {
  const rows: m.Vnode<any,any>[] = [];
  for (const arg of details.args) {
    renderArg(arg.name, arg, rows, 0);
  }
  return m(`div${additionalClasses}`,
      m('h3', details.title),
      m('table.auto-layout',
        rows
      ),
  )
}
