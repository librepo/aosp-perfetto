import * as m from 'mithril';

import {Panel} from './panel';

interface Table {
  name: string
  columns: string[]
}

const sliceTable = {
  name: 'slice',
  columns: ['type', 'ts', 'dur', 'category', 'name']
};

const tables: Table[] = [
  sliceTable,
  {name: 'thread_track', columns: ['type', 'name']},
  {name: 'thread', columns: ['type', 'name']}
]

type TableCol = [string, string];

interface Join {
  from: TableCol
  to: TableCol
}

const joins: Join[] = [
  {from: ['slice', 'track_id'], to: ['thread_track', 'id']},
  {from: ['thread_track', 'utid'], to: ['thread', 'utid']}
];

export class PivotTableRedux extends Panel {
  selectedPivots = new Map<string, Set<string>>();
  selectedAggregations = new Set<string>();

  constructor() {
    super();

    for (const table of tables) {
      this.selectedPivots.set(table.name, new Set());
    }
  }

  renderCanvas(): void {
  }

  generateQuery(): [string, boolean] {
    if (this.selectedAggregations.size === 0) {
      return ['No aggregations selected', false];
    }

    const sliceGroupBy = ['track_id'];
    for (const sliceGroup of this.selectedPivots.get('slice')!!) {
      if (this.selectedAggregations.has(sliceGroup)) {
        return [`Both aggregation and pivot has slice.${sliceGroup}`, false];
      }
      sliceGroupBy.push(sliceGroup)
    }

    const sliceColumns = Array.from(this.selectedAggregations.values()).map(col => `SUM(${col})`).join(', ');
    return [`
        SELECT ${sliceColumns}
        FROM slice
        GROUP BY ${sliceGroupBy.join(', ')}
    `, true];
  }

  viewTable(t: Table) {
    return m('li',
      t.name,
      m('ul',
        t.columns.map(
          col => m(
            'li',
            m('input[type=checkbox]', {
              onclick: (e: InputEvent) => {
                const target = e.target as HTMLInputElement;
                if (target.checked) {
                  this.selectedPivots.get(t.name)!!.add(col);
                } else {
                  this.selectedPivots.get(t.name)!!.delete(col);
                }
              }
            }),
            col
          ))));
  }

  renderQuery() {
    const [result, success] = this.generateQuery();
    if (success) {
      return m('div', result);
    }
    else {
      return m('div', {
        style: {
          color: 'red'
        }
      },
      result);
    }
  }

  view() {
    return m(
      'div',
      {
        style: {
          display: 'flex'
        }
      },
      m('div',
        m('h2', 'Pivots'),
        m('ul',
          tables.map(
            t => this.viewTable(t),
          ))),
      m('div',
        m('ul',
          sliceTable.columns.map(t =>
            m('li',
              m('input[type=checkbox]', {
                onclick: (e: InputEvent) => {
                  const target = e.target as HTMLInputElement;
                  if (target.checked) {
                    this.selectedAggregations.add(t);
                  } else {
                    this.selectedAggregations.delete(t);
                  }
                }
              }),
              t)
          )
        )),
      this.renderQuery()
    );
  }
}