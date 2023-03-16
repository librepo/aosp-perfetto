import * as m from 'mithril';

import {Actions} from '../common/actions';
import {getSchema} from '../common/schema';

import {globals} from './globals';

declare global {
  interface Window {
    m: typeof m;
    getSchema: typeof getSchema;
    globals: typeof globals;
    Actions: typeof Actions;
  }
}

export function registerDebugGlobals() {
  window.getSchema = getSchema;
  window.m = m;
  window.globals = globals;
  window.Actions = Actions;
}
