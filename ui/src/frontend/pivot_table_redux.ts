import * as m from 'mithril';

import {Actions} from '../common/actions';

import {globals} from './globals';
import {Panel} from './panel';

interface Table {
  name: string;
  columns: string[];
}

const sliceTable = {
  name: 'slice',
  columns: ['type', 'ts', 'dur', 'category', 'name']
};

const tables: Table[] = [
  sliceTable,
  {name: 'thread_track', columns: ['type', 'name']},
  {name: 'thread', columns: ['type', 'name']}
];

type TableCol = [string, string];

interface Join {
  from: TableCol;
  to: TableCol;
}

const joins: Join[] = [
  {from: ['slice', 'track_id'], to: ['thread_track', 'id']},
  {from: ['thread_track', 'utid'], to: ['thread', 'utid']}
];

export class PivotTableRedux extends Panel {
  selectedPivots = new Map<string, Set<string>>();
  selectedAggregations = new Set<string>();
  lastQuery: string|null = null;

  constructor() {
    super();

    for (const table of tables) {
      this.selectedPivots.set(table.name, new Set());
    }
  }

  renderCanvas(): void {}

  generateQuery(): [string, boolean] {
    if (this.selectedAggregations.size === 0) {
      return ['No aggregations selected', false];
    }

    const sliceGroupBy = ['track_id'];
    const sliceColumns = ['track_id'];
    const sliceGroups = this.selectedPivots.get('slice');
    if (sliceGroups === undefined) {
      throw Error('should not happen');
    }
    for (const sliceGroup of sliceGroups) {
      if (this.selectedAggregations.has(sliceGroup)) {
        return [`Both aggregation and pivot has slice.${sliceGroup}`, false];
      }
      sliceColumns.push(sliceGroup);
      sliceGroupBy.push(sliceGroup);
    }

    for (const agg of this.selectedAggregations.values()) {
      sliceColumns.push(`SUM(${agg})`);
    }
    return [
      `
        SELECT ${sliceColumns.join(', ')}
        FROM slice
        GROUP BY ${sliceGroupBy.join(', ')}
    `,
      true
    ];
  }

  refresh() {
    const [query, success] = this.generateQuery();
    if (success && query !== this.lastQuery) {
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
    const [result, success] = this.generateQuery();

    const queryDiv =
        success ? m('div', result) : m('div', {style: {color: 'red'}}, result);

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