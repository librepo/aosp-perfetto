import {PivotTableReduxQuery} from '../common/state';

export interface Table {
  name: string;
  columns: string[];
}

export const sliceTable = {
  name: 'slice',
  columns: ['type', 'ts', 'dur', 'category', 'name']
};

export const sliceAggregationColumns = ['ts', 'dur', 'depth'];

export const threadSliceAggregationColumns = [
  'thread_ts',
  'thread_dur',
  'thread_instruction_count',
  'thread_instruction_delta'
];

export const tables: Table[] = [
  sliceTable,
  {
    name: 'process',
    columns: [
      'type',
      'pid',
      'name',
      'parent_upid',
      'uid',
      'android_appid',
      'cmdline'
    ]
  },
  {name: 'thread', columns: ['type', 'name', 'tid', 'upid', 'is_main_thread']},
  {name: 'thread_track', columns: ['type', 'name', 'utid']},
];

// Pair of table name and column name.
export type TableColumn = [string, string];

export class ColumnSet {
  // Should've been Set<TableColumn>, but JavaScript Set does not support custom
  // hashing/equality predicates, so TableColumn is keyed by a string generated
  // by columnKey method.
  backingMap = new Map<string, TableColumn>();

  private static columnKey(column: TableColumn): string {
    // Presumably neither table names nor columns should not contain periods,
    // so this should not lead to collisions.
    return `${column[0]}.${column[1]}`;
  }

  has(column: TableColumn): boolean {
    return this.backingMap.has(ColumnSet.columnKey(column));
  }

  add(column: TableColumn) {
    this.backingMap.set(ColumnSet.columnKey(column), column);
  }

  delete(column: TableColumn) {
    this.backingMap.delete(ColumnSet.columnKey(column));
  }

  values(): Iterable<[string, string]> {
    return this.backingMap.values();
  }
}

export class QueryGeneratorError extends Error {}

function aggregationAlias(
    aggregationIndex: number, rolloverLevel: number): string {
  return `agg_${aggregationIndex}_level_${rolloverLevel}`;
}

function generateInnerQuery(
    pivots: string[],
    aggregations: string[],
    table: string,
    includeTrack: boolean): string {
  const pivotColumns = pivots.concat(includeTrack ? ['track_id'] : []);
  const aggregationColumns: string[] = [];

  for (let i = 0; i < aggregations.length; i++) {
    const agg = aggregations[i];
    aggregationColumns.push(`SUM(${agg}) as ${aggregationAlias(i, 0)}`);
  }

  return `
    select
      ${pivotColumns.concat(aggregationColumns).join(',\n')}
    from ${table}
    group by ${pivotColumns.join(', ')}
  `;
}

function computeSliceTableAggregations(selectedAggregations: ColumnSet):
    {tableName: string, flatAggregations: string[]} {
  let hasThreadSliceColumn = false;
  const allColumns = [];
  for (const [table, column] of selectedAggregations.values()) {
    if (table === 'thread_slice') {
      hasThreadSliceColumn = true;
    }
    allColumns.push(column);
  }

  return {
    tableName: hasThreadSliceColumn ? 'thread_slice' : 'slice',
    flatAggregations: allColumns
  };
}

export function aggregationIndex(
    pivotColumns: number, aggregationNo: number, depth: number) {
  return pivotColumns + aggregationNo * (pivotColumns + 1) +
      (pivotColumns - depth);
}

export function generateQuery(
    selectedPivots: ColumnSet,
    selectedAggregations: ColumnSet): PivotTableReduxQuery {
  const sliceTableAggregations =
      computeSliceTableAggregations(selectedAggregations);
  const slicePivots: string[] = [];
  const nonSlicePivots: string[] = [];

  if (sliceTableAggregations.flatAggregations.length === 0) {
    throw new QueryGeneratorError('No aggregations selected');
  }

  for (const [table, pivot] of selectedPivots.values()) {
    if (table === 'slice' || table === 'thread_slice') {
      slicePivots.push(pivot);
    } else {
      nonSlicePivots.push(`${table}.${pivot}`);
    }
  }

  if (slicePivots.length === 0 && nonSlicePivots.length === 0) {
    throw new QueryGeneratorError('No pivots selected');
  }

  const outerAggregations = [];
  const prefixedSlicePivots = slicePivots.map(p => `preaggregated.${p}`);
  const totalPivotsArray = nonSlicePivots.concat(prefixedSlicePivots);
  for (let i = 0; i < sliceTableAggregations.flatAggregations.length; i++) {
    const agg = `preaggregated.${aggregationAlias(i, 0)}`;
    outerAggregations.push(`SUM(${agg}) as ${aggregationAlias(i, 0)}`);

    for (let level = 1; level < totalPivotsArray.length; level++) {
      outerAggregations.push(`SUM(SUM(${agg})) over (partition by ${
          totalPivotsArray.slice(0, totalPivotsArray.length - level)
              .join(', ')}) as ${aggregationAlias(i, level)}`);
    }

    outerAggregations.push(`SUM(SUM(${agg})) over () as ${
        aggregationAlias(i, totalPivotsArray.length)}`);
  }

  const joins = `
    join thread_track on thread_track.id = preaggregated.track_id
    join thread using (utid)
    join process using (upid)
  `;

  const text = `
    select
      ${
      nonSlicePivots.concat(prefixedSlicePivots, outerAggregations).join(',\n')}
    from (
      ${
      generateInnerQuery(
          slicePivots,
          sliceTableAggregations.flatAggregations,
          sliceTableAggregations.tableName,
          nonSlicePivots.length > 0)}
    ) preaggregated
    ${nonSlicePivots.length > 0 ? joins : ''}
    group by ${nonSlicePivots.concat(prefixedSlicePivots).join(', ')}
  `;

  return {
    text,
    metadata: {
      pivotColumns: nonSlicePivots.concat(slicePivots.map(
          column => `${sliceTableAggregations.tableName}.${column}`)),
      aggregationColumns: sliceTableAggregations.flatAggregations.map(
          agg => `SUM(${sliceTableAggregations.tableName}.${agg})`)
    }
  };
}
