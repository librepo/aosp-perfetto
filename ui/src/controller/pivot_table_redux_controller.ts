import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {featureFlags} from '../common/feature_flags';
import {ColumnType} from '../common/query_result';
import {aggregationIndex} from '../frontend/pivot_table_redux_query_generator';

import {AreaSelectionHandler} from './area_selection_handler';
import {Controller} from './controller';
import {globals} from './globals';

export const PIVOT_TABLE_REDUX_FLAG = featureFlags.register({
  id: 'pivotTableRedux',
  name: 'Pivot tables V2',
  description: 'Second version of pivot table',
  defaultValue: false,
});

export interface PivotTree {
  startIndex: number;
  endIndex: number;
  isCollapsed: boolean;
  aggregationValues: ColumnType[];
  children: Map<ColumnType, PivotTree>;
}

class TreeBuilder {
  private root = TreeBuilder.createNode(0);
  lastRow: ColumnType[]|null = null;
  pivotColumns: number;
  aggregations: number;

  constructor(pivotColumns: number, aggregations: number) {
    this.pivotColumns = pivotColumns;
    this.aggregations = aggregations;
  }

  aggregationIndex(aggregationNo: number, depth: number) {
    return aggregationIndex(this.pivotColumns, aggregationNo, depth);
  }

  buildNode(rowId: number, row: ColumnType[], depth: number): PivotTree {
    const node = TreeBuilder.createNode(rowId);
    for (let i = 0; i < this.aggregations; i++) {
      node.aggregationValues.push(row[this.aggregationIndex(i, depth)]);
    }
    return node;
  }

  updateEnds(rowId: number, tree: PivotTree, startDepth: number) {
    if (this.lastRow === null) {
      throw new Error('should not happen');
    }
    for (let i = startDepth; i + 1 < this.pivotColumns; i++) {
      const nextTree = tree.children.get(this.lastRow[i]);
      if (nextTree === undefined) {
        throw new Error('should not happen');
      }

      nextTree.endIndex = rowId;
      tree = nextTree;
    }
  }

  ingestRow(rowId: number, row: ColumnType[]) {
    if (this.lastRow === null) {
      let tree = this.root;
      for (let i = 0; i + 1 < this.pivotColumns; i++) {
        const value = row[i];
        tree =
            TreeBuilder.insertChild(tree, value, this.buildNode(rowId, row, i));
      }
    } else {
      let tree = this.root;
      let updatedEnds = false;
      for (let i = 0; i + 1 < this.pivotColumns; i++) {
        const nextTree = tree.children.get(row[i]);
        if (nextTree === undefined) {
          if (!updatedEnds) {
            this.updateEnds(rowId, tree, i);
            updatedEnds = true;
          }
          tree = TreeBuilder.insertChild(
              tree, row[i], this.buildNode(rowId, row, i));
        } else {
          tree = nextTree;
        }
      }
    }
    this.lastRow = row;
  }

  finalize(rowCount: number): PivotTree {
    this.root.endIndex = rowCount;
    return this.root;
  }

  static insertChild(tree: PivotTree, key: ColumnType, child: PivotTree):
      PivotTree {
    tree.children.set(key, child);
    return child;
  }

  static createNode(startIndex: number): PivotTree {
    return {
      startIndex,
      endIndex: startIndex,
      isCollapsed: false,
      children: new Map(),
      aggregationValues: []
    };
  }
}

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
    if (!PIVOT_TABLE_REDUX_FLAG.get()) {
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
      console.log(`executing query ${query.text}`);

      this.engine.query(query.text).then(async (result) => {
        try {
          await result.waitAllRows();
        } catch {
          // do nothing
        }

        const columns = result.columns();
        const rows: ColumnType[][] = [];

        const treeBuilder = new TreeBuilder(
            query.metadata.pivotColumns.length,
            query.metadata.aggregationColumns.length);

        for (const it = result.iter({}); it.valid(); it.next()) {
          const rowId = rows.length;
          const row: ColumnType[] = [];
          for (const column of columns) {
            row.push(it.get(column));
          }
          rows.push(row);
          treeBuilder.ingestRow(rowId, row);
        }

        // TODO: create an action to set the rows instead, ditto for query
        globals.dispatch(Actions.setPivotStateReduxState({
          pivotTableState: {
            queryId: this.lastStartedQueryId,
            query: null,
            queryResult: {
              rows,
              tree: treeBuilder.finalize(rows.length),
              metadata: query.metadata,
            },
            enabled: true
          }
        }));
      });
    }

    globals.dispatch(Actions.togglePivotTableRedux({enabled: hasSelection}));
  }
}