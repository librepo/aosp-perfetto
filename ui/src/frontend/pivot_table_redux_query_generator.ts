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
  {name: 'thread_track', columns: ['type', 'name', 'utid']},
  {name: 'thread', columns: ['type', 'name', 'tid', 'upid', 'is_main_thread']},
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
  }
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

console.log(joins);

export class QueryGeneratorError extends Error {}

function aggregationAlias(
  aggregationIndex: number,
  rolloverLevel: number
) : string {
  return `agg_${aggregationIndex}_level_${rolloverLevel}`;
}

function generateInnerQuery(
  pivots: string[],
  aggregations: string[],
  table: string,
  includeTrack: boolean
): string {
  const pivotColumns = pivots.concat(includeTrack ? ['track_id'] : []);
  const aggregationColumns: string[] = [];

  for (let i = 0; i < aggregations.length; i++) {
    const agg = aggregations[i];
    aggregationColumns.push(`SUM(${agg}) as ${aggregationAlias(i, 0)}`);

    if (pivotColumns.length > 1) {
      for (let j = 1; j < pivotColumns.length; j++) {
        aggregationColumns.push(`SUM(SUM(${agg})) over (partition by ${
          pivotColumns.slice(0, j).join(', ')
        }${
          includeTrack ? ', track_id' : ''
        }) as ${aggregationAlias(i, pivotColumns.length - j)}`);
      }
    }
  }

  return `
    select
      ${pivotColumns.concat(aggregationColumns).join(',\n')}
    from ${table}
    group by ${pivotColumns.join(', ')}
  `;
}

function computeSliceTableAggregations(
  selectedAggregations: Map<string, Set<string>>
): {tableName: string, flatAggregations: string[]} {
  const threadSliceAggregations = selectedAggregations.get('thread_slice');
  const sliceAggregations = selectedAggregations.get('slice');

  if (threadSliceAggregations === undefined || sliceAggregations === undefined) {
    throw new QueryGeneratorError("should not happen");
  }

  return {
    tableName: threadSliceAggregations.size > 0 ? 'thread_slice' : 'slice',
    flatAggregations: [...sliceAggregations, ...threadSliceAggregations]
  };
}

export function generateQuery(
    selectedPivots: Map<string, Set<string>>,
    selectedAggregations: Map<string, Set<string>>,
    _argumentPivots: Set<string>): string {
  const sliceTableAggregations = computeSliceTableAggregations(selectedAggregations);
  const slicePivots: string[] = [];
  const nonSlicePivots: string[] = [];

  if (sliceTableAggregations.flatAggregations.length === 0) {
    throw new QueryGeneratorError("no aggregations selected");
  }

  for (const [table, pivots] of selectedPivots.entries()) {
    if (table === 'slice' || table === 'thread_slice') {
      slicePivots.push(...pivots);
      continue;
    }
    for (const pivot of pivots) {
      nonSlicePivots.push(`${table}.${pivot}`);
    }
  }

  if (slicePivots.length === 0 && nonSlicePivots.length === 0) {
    throw new QueryGeneratorError("no pivots selected");
  }

  const outerAggregations = [];
  const totalPivots = slicePivots.length + nonSlicePivots.length;
  for (let i = 0; i < sliceTableAggregations.flatAggregations.length; i++) {
    for (let j = 0; j < slicePivots.length; j++) {
      const agg = `preaggregated.${aggregationAlias(i, j)}`;
      outerAggregations.push(`SUM(${agg}) as ${
        aggregationAlias(i, j)
      }`);
    }

    const agg = `preaggregated.${aggregationAlias(i, 0)}`;
    if (nonSlicePivots.length > 1) {
      for (let j = 1; j < nonSlicePivots.length; j++) {
        outerAggregations.push(`SUM(SUM(${agg})) over (partition by ${
          nonSlicePivots.slice(0, j).join(', ')
        }) as ${aggregationAlias(i, totalPivots - j)}`);
      }
    }
  }

  const joins = `
    join thread_track on thread_track.id = preaggregated.track_id
    join thread using (utid)
    join process using (upid)
  `;

  const prefixedSlicePivots = slicePivots.map(p => `preaggregated.${p}`);
  return `
    select
      ${nonSlicePivots.concat(prefixedSlicePivots, outerAggregations).join(',\n')}
    from (
      ${generateInnerQuery([...slicePivots], sliceTableAggregations.flatAggregations, sliceTableAggregations.tableName, nonSlicePivots.length > 0)}
    ) preaggregated
    ${nonSlicePivots.length > 0 ? joins : ''}
    group by ${nonSlicePivots.concat(prefixedSlicePivots).join(', ')}
  `;
}
