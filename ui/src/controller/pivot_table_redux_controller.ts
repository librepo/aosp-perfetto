import {Actions} from '../common/actions';
import {Engine} from '../common/engine';
import {featureFlags} from '../common/feature_flags';
import {ColumnType} from '../common/query_result';

import {Controller} from './controller';
import {globals} from './globals';

export const PIVOT_TABLE_REDUX_FLAG = featureFlags.register({
  id: 'pivotTableRedux',
  name: 'Pivot tables V2',
  description: 'Second version of pivot table',
  defaultValue: false,
});

// Node in the hierarchical pivot tree, does not store rows by itself, but
// contains index ranges instead.
export interface PivotTree {
  startIndex: number;
  endIndex: number;
  // Whether the node should be collapsed in the UI, false by default and can
  // be toggled with the button.
  isCollapsed: boolean;
  children: Map<ColumnType, PivotTree>;
}

// Auxiliary class to build the tree from query response.
class TreeBuilder {
  private root = TreeBuilder.createNode(0);
  lastRow: ColumnType[]|null = null;
  pivotColumns: number;

  constructor(pivotColumns: number) {
    this.pivotColumns = pivotColumns;
  }

  updateEnds(rowId: number, tree: PivotTree, startDepth: number) {
    if (this.lastRow === null) {
      throw new Error('updateEnds called when this.lastRow === null');
    }
    for (let i = startDepth; i + 1 < this.pivotColumns; i++) {
      const nextTree = tree.children.get(this.lastRow[i]);
      if (nextTree === undefined) {
        throw new Error(
            'internal consistency error: missing intermediate ' +
            'nodes for already inserted error');
      }

      nextTree.endIndex = rowId;
      tree = nextTree;
    }
  }

  // Add incoming row to the tree being built
  ingestRow(rowId: number, row: ColumnType[]) {
    let tree = this.root;
    if (this.lastRow === null) {
      // This is the first row being added, initialize the tree with it.
      for (let i = 0; i + 1 < this.pivotColumns; i++) {
        const value = row[i];
        tree =
            TreeBuilder.insertChild(tree, value, TreeBuilder.createNode(rowId));
      }
    } else {
      let updatedEnds = false;
      for (let i = 0; i + 1 < this.pivotColumns; i++) {
        const nextTree = tree.children.get(row[i]);
        if (nextTree === undefined) {
          if (!updatedEnds) {
            // Up to that point, we have traversed only the nodes that have
            // already been in the tree, which means we'll start adding new
            // ones and need to update the range for the previous path.
            this.updateEnds(rowId, tree, i);
            updatedEnds = true;
          }
          // Insert the new node into the tree, and make variable `tree` point
          // to the newly created node.
          tree = TreeBuilder.insertChild(
              tree, row[i], TreeBuilder.createNode(rowId));
        } else {
          tree = nextTree;
        }
      }
    }
    this.lastRow = row;
  }

  build(rowCount: number): PivotTree {
    this.root.endIndex = rowCount;
    return this.root;
  }

  // Helper method that inserts child node into the tree and returns it, used
  // for more concise modification of local variable pointing to the current
  // node being built.
  static insertChild(tree: PivotTree, key: ColumnType, child: PivotTree):
      PivotTree {
    tree.children.set(key, child);
    return child;
  }

  // Initialize PivotTree with default values
  static createNode(startIndex: number): PivotTree {
    return {
      startIndex,
      endIndex: startIndex,
      isCollapsed: false,
      children: new Map(),
    };
  }
}

// Controller responsible for showing the panel with pivot table, as well as
// executing its queries and post-processing query results.
export class PivotTableReduxController extends Controller<{}> {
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

    const state = globals.state.pivotTableRedux;
    if (state.queryId > this.lastStartedQueryId && state.query !== null) {
      this.lastStartedQueryId = state.queryId;
      const query = state.query;

      this.engine.query(query.text).then(async (result) => {
        try {
          await result.waitAllRows();
        } catch {
          // waitAllRows() frequently throws an exception, which is ignored in
          // its other calls, so it's ignored here as well.
        }

        const columns = result.columns();
        const rows: ColumnType[][] = [];

        const treeBuilder = new TreeBuilder(query.metadata.pivotColumns.length);

        for (const it = result.iter({}); it.valid(); it.next()) {
          const rowId = rows.length;
          const row: ColumnType[] = [];
          for (const column of columns) {
            row.push(it.get(column));
          }
          rows.push(row);
          treeBuilder.ingestRow(rowId, row);
        }

        globals.dispatch(Actions.setPivotStateReduxState({
          pivotTableState: {
            queryId: this.lastStartedQueryId,
            query: null,
            queryResult: {
              rows,
              tree: treeBuilder.build(rows.length),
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