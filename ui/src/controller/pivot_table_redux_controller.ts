import {Actions} from '../common/actions';
import {PIVOT_TABLE_FLAG} from '../frontend/keyboard_event_handler';

import {AreaSelectionHandler} from './area_selection_handler';
import {Controller} from './controller';
import {globals} from './globals';
import {Engine} from "../common/engine";

export class PivotTableReduxController extends Controller<{}> {
  areaSelectionHandler = new AreaSelectionHandler();
  engine: Engine;

  constructor(engine: Engine) {
    super({});
    this.engine = engine;
  }

  run() {
    if (!PIVOT_TABLE_FLAG.get()) {
      return;
    }

    const selection = globals.state.currentSelection;
    const hasSelection = selection !== null;
    const [changed, areaSelection] = this.areaSelectionHandler.getAreaChange();
    if (changed && areaSelection !== undefined) {
      for (const track of areaSelection.tracks) {
        console.log(`selected track ${track}`);
      }
    }

    globals.dispatch(Actions.togglePivotTableRedux({enabled: hasSelection}));
  }
}