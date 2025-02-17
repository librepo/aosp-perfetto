// Copyright (C) 2025 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import m from 'mithril';
import {PivotTableState} from './pivot_table_state';
import {Spinner} from '../../../../widgets/spinner';
import {
  BasicTable,
  ColumnDescriptor,
  ReorderableColumns,
} from '../../../../widgets/basic_table';
import {PivotTreeNode} from './pivot_tree_node';
import {Button} from '../../../../widgets/button';
import {Icons} from '../../../../base/semantic_icons';
import {sqlValueToReadableString} from '../../../../trace_processor/sql_utils';
import {LegacyTableColumn, tableColumnId} from '../legacy_table/table_column';
import {MenuDivider, MenuItem, PopupMenu} from '../../../../widgets/menu';
import {Anchor} from '../../../../widgets/anchor';
import {
  renderColumnIcon,
  renderSortMenuItems,
} from '../legacy_table/table_header';
import {SelectColumnMenu} from '../legacy_table/select_column_menu';
import {SqlColumn} from '../legacy_table/sql_column';
import {buildSqlQuery} from '../legacy_table/query_builder';
import {Aggregation, AGGREGATIONS} from './aggregations';
import {aggregationId, pivotId} from './ids';

export interface PivotTableConfig {
  readonly state: PivotTableState;
}

export class PivotTable implements m.ClassComponent<PivotTableConfig> {
  private readonly state: PivotTableState;

  constructor(vnode: m.CVnode<PivotTableConfig>) {
    this.state = vnode.attrs.state;
  }

  view() {
    const data = this.state.getData();
    if (data === undefined) {
      return m(Spinner);
    }
    const pivotColumns: ColumnDescriptor<PivotTreeNode>[] = this.state
      .getPivots()
      .map((pivot, index) => ({
        title: this.renderPivotColumnHeader(pivot, index),
        render: (node) => [
          // Do not show the expand/collapse button for the last pivot.
          node.getPivotIndex() === index &&
            index + 1 !== this.state.getPivots().length &&
            m(Button, {
              icon: node.collapsed ? Icons.ExpandDown : Icons.ExpandUp,
              onclick: () => (node.collapsed = !node.collapsed),
            }),
          index < node.getPivotIndex() && m('span.indent'),
          sqlValueToReadableString(node.getPivotValue(index)),
          index > node.getPivotIndex() && node.collapsed && '...',
        ],
      }));
    const aggregationColumns: ColumnDescriptor<PivotTreeNode>[] = this.state

      .getAggregations()
      .map((agg, index) => ({
        title: this.renderAggregationColumnHeader(agg, index),
        render: (node) =>
          sqlValueToReadableString(node.getAggregationValue(index)),
      }));
    const nodes: PivotTreeNode[] = [...data.listDescendants()];
    return m(BasicTable<PivotTreeNode>, {
      extraClasses: 'pivot-table',
      data: nodes,
      columns: [
        new ReorderableColumns(pivotColumns, (from, to) =>
          this.state.movePivot(from, to),
        ),
        new ReorderableColumns(aggregationColumns, (from, to) =>
          this.state.moveAggregation(from, to),
        ),
      ],
    });
  }

  renderPivotColumnHeader(pivot: LegacyTableColumn, index: number) {
    const sorted = this.state.isSortedByPivot(pivot);
    return m(
      PopupMenu,
      {
        trigger: m(Anchor, {icon: renderColumnIcon(sorted)}, pivotId(pivot)),
      },
      [
        renderSortMenuItems(sorted, (direction) =>
          this.state.sortByPivot(pivot, direction),
        ),
        this.state.getPivots().length > 1 &&
          m(MenuItem, {
            label: 'Remove',
            icon: Icons.Delete,
            onclick: () => this.state.removePivot(index),
          }),

        m(MenuDivider),
        m(
          MenuItem,
          {
            label: 'Add pivot',
            icon: Icons.AddColumn,
          },
          m(SelectColumnMenu, {
            columns: this.state.table.columns.map((column) => ({
              key: tableColumnId(column),
              column,
            })),
            manager: {
              filters: this.state.filters,
              trace: this.state.trace,
              getSqlQuery: (columns: {[key: string]: SqlColumn}) =>
                buildSqlQuery({
                  table: this.state.table.name,
                  columns,
                  filters: this.state.filters.get(),
                }),
            },
            existingColumnIds: new Set(this.state.getPivots().map(pivotId)),
            onColumnSelected: (column) => this.state.addPivot(column, index),
          }),
        ),
      ],
    );
  }

  renderAggregationColumnHeader(agg: Aggregation, index: number) {
    const sorted = this.state.isSortedByAggregation(agg);
    return m(
      PopupMenu,
      {
        trigger: m(
          Anchor,
          {icon: renderColumnIcon(sorted)},
          aggregationId(agg),
        ),
      },
      [
        renderSortMenuItems(sorted, (direction) =>
          this.state.sortByAggregation(agg, direction),
        ),
        // Do not remove count aggregation to ensure that there is always at least one aggregation.
        agg.op !== 'count' &&
          m(MenuItem, {
            label: 'Remove',
            icon: Icons.Delete,
            onclick: () => this.state.removeAggregation(index),
          }),
        // Do not change aggregation for count (as it's the only one which doesn't require a column).
        agg.op !== 'count' &&
          m(
            MenuItem,
            {
              label: 'Change aggregation',
              icon: Icons.Change,
            },
            AGGREGATIONS.filter((a) => a !== agg.op).map((a) =>
              m(MenuItem, {
                label: a,
                onclick: () =>
                  this.state.replaceAggregation(index, {
                    op: a,
                    column: agg.column,
                  }),
              }),
            ),
          ),
        m(MenuItem, {
          label: 'Duplicate',
          icon: Icons.Copy,
          onclick: () => this.state.addAggregation(agg, index + 1),
        }),
        m(MenuDivider),
        m(
          MenuItem,
          {
            label: 'Add aggregation',
            icon: Icons.AddColumn,
          },
          m(SelectColumnMenu, {
            columns: this.state.table.columns.map((column) => ({
              key: tableColumnId(column),
              column,
            })),
            manager: {
              filters: this.state.filters,
              trace: this.state.trace,
              getSqlQuery: (columns: {[key: string]: SqlColumn}) =>
                buildSqlQuery({
                  table: this.state.table.name,
                  columns,
                  filters: this.state.filters.get(),
                }),
            },
            columnMenu: (column) => ({
              rightIcon: '',
              children: AGGREGATIONS.map((agg) =>
                m(MenuItem, {
                  label: agg,
                  onclick: () =>
                    this.state.addAggregation({op: agg, column}, index),
                }),
              ),
            }),
          }),
        ),
      ],
    );
  }
}
