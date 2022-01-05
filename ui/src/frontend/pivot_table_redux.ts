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

  generateQuery(): string {
    const sliceColumns = this.selectedAggregations;
    console.log(sliceColumns);
    if (sliceColumns.size === 0) {
      return '';
    }
    return `
        SELECT ${Array.from(sliceColumns.values()).join(', ')}
        FROM slice
        GROUP BY track_id
    `;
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
      m('div', this.generateQuery())
    );
  }
}