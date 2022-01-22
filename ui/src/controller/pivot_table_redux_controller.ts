import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {ColumnType} from '../common/query_result';
import {PIVOT_TABLE_FLAG} from '../frontend/keyboard_event_handler';

import {AreaSelectionHandler} from './area_selection_handler';
import {Controller} from './controller';
import {globals} from './globals';

export class PivotTableReduxController extends Controller<{}> {
  areaSelectionHandler = new AreaSelectionHandler();
  engine: Engine;
  lastStartedQueryId: number;

  constructor(args: {engine: Engine}) {
    super({});
    this.engine = args.engine;
    this.lastStartedQueryId = 0;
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

    const state = globals.state.pivotTableRedux;
    if (state.queryId > this.lastStartedQueryId && state.query !== null) {
      this.lastStartedQueryId = state.queryId;
      const query = state.query;
      console.log(`executing query ${query}`);

      this.engine.query(query).then(async (result) => {
        try {
          await result.waitAllRows();
        } catch {
          // do nothing
        }

        const columns = result.columns();
        const rows: ColumnType[][] = [];
        for (const it = result.iter({}); it.valid(); it.next()) {
          const row: ColumnType[] = [];
          for (const column of columns) {
            row.push(it.get(column));
          }
          rows.push(row);
        }
        console.log(rows);

        // TODO: create an action to set the rows instead, ditto for query
        globals.dispatch(Actions.setPivotStateReduxState({
          pivotTableState: {
            queryId: this.lastStartedQueryId,
            query: null,
            queryResult: rows,
            enabled: true
          }
        }));
      });
    }

    globals.dispatch(Actions.togglePivotTableRedux({enabled: hasSelection}));
  }
}