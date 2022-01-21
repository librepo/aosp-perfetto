import * as m from 'mithril';

import {Actions} from '../common/actions';

import {globals} from './globals';
import {Panel} from './panel';
import {
  generateQuery,
  QueryGeneratorError,
  sliceTable,
  Table,
  tables
} from './pivot_table_redux_query_generator';

export class PivotTableRedux extends Panel {
  selectedPivots = new Map<string, Set<string>>();
  argumentValue = '';
  pivotArguments = new Set<string>();
  selectedAggregations = new Set<string>();
  lastQuery: string|null = null;

  constructor() {
    super();

    for (const table of tables) {
      this.selectedPivots.set(table.name, new Set());
    }
  }

  renderCanvas(): void {}

  generateQuery(): string {
    return generateQuery(this.selectedPivots, this.selectedAggregations, this.pivotArguments);
  }

  refresh() {
    try {
      const query = this.generateQuery();
      if (query !== this.lastQuery) {
        this.lastQuery = query;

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
                    m('input[type=checkbox]', {
                      onclick: (e: InputEvent) => {
                        const target = e.target as HTMLInputElement;
                        const tablePivots = this.selectedPivots.get(t.name);
                        if (tablePivots === undefined) {
                          throw Error('should not happen');
                        }
                        if (target.checked) {
                          tablePivots.add(col);
                        } else {
                          tablePivots.delete(col);
                        }
                        this.refresh();
                      }
                    }),
                    col))));
  }

  renderQuery() {
    let queryDiv: m.Vnode|string = '';
    try {
      queryDiv = m('pre', this.generateQuery());
    } catch (e) {
      if (e instanceof QueryGeneratorError) {
        queryDiv = m('div', {style: {color: 'red'}}, e.message);
      }
    }

    const state = globals.state.pivotTableRedux;
    if (state.query !== null && state.queryResult === null) {
      return m('div', queryDiv, 'loading...');
    }
    if (state.queryResult !== null) {
      const table =
          m('table',
            state.queryResult.map(
                row => m('tr', row.map(cell => m('td', `${cell}`)))));
      return m('div', queryDiv, table);
    }

    return queryDiv;
  }

  view() {
    return m(
        'div',
        {style: {display: 'flex'}},
        m('div',
          m('h2', 'Pivots'),
          m('ul',
            tables.map(
                t => this.viewTable(t),
                ))),
        m('div',
          m('h2', 'Slice argument pivots'),
          m('input', {
            oninput: (e: InputEvent) => {
              const target = e.target as HTMLInputElement;
              this.argumentValue = target.value;
            }
          }),
          m('button',
            {
              onclick: () => {
                this.pivotArguments.add(this.argumentValue);
                globals.rafScheduler.scheduleFullRedraw();
              }
            },
            'Add'),
          m('ul',
            Array.from(this.pivotArguments)
                .map(
                    e =>
                        m('li',
                          e,
                          m('button',
                            {
                              onclick: () => {
                                this.pivotArguments.delete(e);
                                globals.rafScheduler.scheduleFullRedraw();
                              }
                            },
                            'x'))))),
        m('div',
          m('ul',
            sliceTable.columns.map(
                t =>
                    m('li',
                      m('input[type=checkbox]', {
                        onclick: (e: InputEvent) => {
                          const target = e.target as HTMLInputElement;
                          if (target.checked) {
                            this.selectedAggregations.add(t);
                          } else {
                            this.selectedAggregations.delete(t);
                          }
                          this.refresh();
                        }
                      }),
                      t)))),
        this.renderQuery());
  }
}