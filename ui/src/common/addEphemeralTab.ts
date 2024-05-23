import {uuidv4} from '../base/uuid';
import {BottomTab} from '../frontend/bottom_tab';
import {globals} from '../frontend/globals';
import {BottomTabToTabAdapter} from '../public/utils';
import {Actions} from './actions';

export function addEphemeralTab(tab: BottomTab, uriPrefix: string): void {
  const uri = uriPrefix + '#' + uuidv4();

  globals.tabManager.registerTab({
    uri,
    content: new BottomTabToTabAdapter(tab),
    isEphemeral: true,
  });

  globals.dispatch(Actions.showTab({uri}));
}
