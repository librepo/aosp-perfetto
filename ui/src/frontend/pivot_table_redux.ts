import * as m from 'mithril';

import {Actions} from '../common/actions';
import {ColumnType} from '../common/query_result';
import {PivotTableReduxQuery, PivotTableReduxResult} from '../common/state';
import {PivotTree} from '../controller/pivot_table_redux_controller';

import {globals} from './globals';
import {Panel} from './panel';
import {
  ColumnSet,
  generateQuery,
  QueryGeneratorError,
  sliceAggregationColumns,
  Table, TableColumn,
  tables,
  threadSliceAggregationColumns
} from './pivot_table_redux_query_generator';

interface ColumnSetCheckboxAttrs {
  set: ColumnSet;
  setKey: TableColumn;
}

// Helper component that controls whether a particular key is present in a
// ColumnSet.
class ColumnSetCheckbox implements m.ClassComponent<ColumnSetCheckboxAttrs> {
  view(vnode: m.Vnode<ColumnSetCheckboxAttrs>) {
    return m('input[type=checkbox]', {
      onclick: (e: InputEvent) => {
        const target = e.target as HTMLInputElement;
        if (target.checked) {
          vnode.attrs.set.add(vnode.attrs.setKey);
        } else {
          vnode.attrs.set.delete(vnode.attrs.setKey);
        }
        globals.rafScheduler.scheduleFullRedraw();
      }
    });
  }
}

export class PivotTableRedux extends Panel {
  // Should've been Set<TableColumn>, but JavaScript Set does not support custom
  // hashing/equality predicates, so TableColumn is keyed by a string generated
  // by columnKey method.
  selectedPivotsMap = new ColumnSet();
  selectedAggregations = new ColumnSet();
  lastQuery: string|null = null;
  editMode = true;

  renderCanvas(): void {}

  generateQuery(): PivotTableReduxQuery {
    return generateQuery(this.selectedPivotsMap, this.selectedAggregations);
  }

  refresh() {
    try {
      const query = this.generateQuery();
      if (query.text !== this.lastQuery) {
        this.lastQuery = query.text;

        const lastPivotTableState = globals.state.pivotTableRedux;
        globals.dispatch(Actions.setPivotStateReduxState({
          pivotTableState: {
            query,
            queryId: lastPivotTableState.queryId + 1,
            enabled: true,
            queryResult: null
          }
        }));
      }
    } catch (e) {
      // Ignore query generation error.
    }
    globals.rafScheduler.scheduleFullRedraw();
  }

  viewTable(t: Table) {
    return m(
        'li',
        t.name,
        m('ul',
          t.columns.map(
              col =>
                  m('li',
                    m(ColumnSetCheckbox, {
                      set: this.selectedPivotsMap,
                      setKey: [t.name, col],
                    }),
                    col))));
  }

  renderResultsView() {
    return m(
        '.pivot-table-container',
        m('button',
          {
            onclick: () => {
              this.editMode = true;
              globals.rafScheduler.scheduleFullRedraw();
            }
          },
          'Edit'),
        this.renderResultsTable());
  }

  renderInnerCell(tree: PivotTree, rowId: number, value: ColumnType): m.Vnode {
    if (rowId !== tree.startIndex || tree.endIndex === tree.startIndex + 1) {
      return m('td.indented', `${value}`);
    }

    const pathSegment = tree;
    const button =
        m('button',
          {
            onclick: () => {
              pathSegment.isCollapsed = true;
              globals.rafScheduler.scheduleFullRedraw();
            }
          },
          m('i.material-icons', 'expand_less'));

    return m('td', button, `${value}`);
  }

  renderTree(
      path: PivotTree[], tree: PivotTree, result: PivotTableReduxResult,
      sink: m.Vnode[]) {
    // TODO: handle the state when the current tree is collapsed, in the
    // beginning of the function

    if (tree.isCollapsed) {
      const onlyRow = result.rows[tree.startIndex];
      const renderedCells = [];
      for (let j = 0; j + 1 < path.length; j++) {
        renderedCells.push(
            this.renderInnerCell(path[j], tree.startIndex, onlyRow[j]));
      }

      const colspan = result.treeDepth - path.length + 1;
      const button =
          m('button',
            {
              onclick: () => {
                tree.isCollapsed = false;
                globals.rafScheduler.scheduleFullRedraw();
              }
            },
            m('i.material-icons', 'expand_more'));

      renderedCells.push(
          m('td', {colspan}, button, `${onlyRow[path.length - 1]}`));

      for (let j = result.treeDepth; j < onlyRow.length; j++) {
        renderedCells.push(m('td', `${onlyRow[j]}`));
      }

      sink.push(m('tr', renderedCells));
      return;
    }

    if (tree.children.size > 0) {
      for (const childTree of tree.children.values()) {
        path.push(childTree);
        this.renderTree(path, childTree, result, sink);
        path.pop();
      }
    } else {
      for (let i = tree.startIndex; i < tree.endIndex; i++) {
        const renderedCells = [];
        const row = result.rows[i];
        for (let j = 0; j < row.length; j++) {
          if (j < path.length) {
            renderedCells.push(this.renderInnerCell(path[j], i, row[j]));
          } else {
            renderedCells.push(m(`td`, `${row[j]}`));
          }
        }

        sink.push(m('tr', renderedCells));
      }
    }
  }

  renderResultsTable() {
    const state = globals.state.pivotTableRedux;
    if (state.query !== null || state.queryResult === null) {
      return m('div', 'Loading...');
    }

    const rows: m.Vnode[] = [];
    this.renderTree([], state.queryResult.tree, state.queryResult, rows);

    return m('table.query-table.pivot-table', m('tbody', rows));
  }

  renderQuery() {
    try {
      return m(
          'div',
          m('pre', this.generateQuery()),
          m('button',
            {
              onclick: () => {
                this.editMode = false;
                this.refresh();
                globals.rafScheduler.scheduleFullRedraw();
              }
            },
            'Execute'));
    } catch (e) {
      if (e instanceof QueryGeneratorError) {
        return m('div', {style: {color: 'red'}}, e.message);
      }
    }

    return '';
  }

  view() {
    return this.editMode ? this.renderEditView() : this.renderResultsView();
  }

  renderEditView() {
    return m(
        '.pivot-table-redux',
        {style: {display: 'flex'}},
        m('div',
          m('h2', 'Pivots'),
          m('ul',
            tables.map(
                t => this.viewTable(t),
                ))),
        m('div',
          m('ul',
            ...sliceAggregationColumns.map(
                t =>
                    m('li',
                      m(ColumnSetCheckbox, {
                        set: this.selectedAggregations,
                        setKey: ['slice', t],
                      }),
                      t)),
            ...threadSliceAggregationColumns.map(
                t =>
                    m('li',
                      m(ColumnSetCheckbox, {
                        set: this.selectedAggregations,
                        setKey: ['thread_slice', t],
                      }),
                      `thread_slice.${t}`)))),
        this.renderQuery());
  }
}