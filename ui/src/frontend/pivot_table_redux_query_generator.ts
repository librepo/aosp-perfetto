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

export function generateQuery(
    selectedPivots: Map<string, Set<string>>,
    selectedAggregations: Map<string, Set<string>>,
    argumentPivots: Set<string>): string {
  console.log(selectedPivots);
  const flatAggregations: string[] = [];
  for (const agg of selectedAggregations.values()) {
    agg.forEach(a => flatAggregations.push(a));
  }
  const threadColumnsSelected = selectedAggregations.get('thread_slice');
  const tableName =
      (threadColumnsSelected !== undefined && threadColumnsSelected.size > 0) ?
      'thread_slice' :
      'slice';

  if (flatAggregations.length === 0) {
    throw new QueryGeneratorError('No aggregations selected');
  }

  const sliceGroupBy = [];
  const sliceColumns = [];
  const sliceGroups = selectedPivots.get('slice');
  if (sliceGroups === undefined) {
    throw new QueryGeneratorError('should not happen');
  }
  for (const sliceGroup of sliceGroups) {
    if (flatAggregations.indexOf(sliceGroup) !== -1) {
      throw new QueryGeneratorError(
          `Both aggregation and pivot has slice.${sliceGroup}`);
    }
    sliceColumns.push(sliceGroup);
    sliceGroupBy.push(sliceGroup);
  }
  let no = 0;
  for (const argPivot of argumentPivots) {
    const name = `arg_${no++}`;
    // TODO: proper quoting for strings
    const arg = `extract_arg(arg_set_id, '${argPivot}')`;
    sliceColumns.push(`${arg} as ${name}`);
    sliceGroupBy.push(arg);
  }

  if (sliceGroupBy.length === 0) {
    throw new QueryGeneratorError('no pivot columns selected');
  }

  for (const agg of flatAggregations.values()) {
    for (let p = 1; p <= sliceGroupBy.length; p++) {
      const partition = sliceGroupBy.slice(0, p).join(', ');
      sliceColumns.push(`SUM(SUM(${agg})) over (partition by ${partition})`);
      sliceColumns.push(`SUM(COUNT(${agg})) over (partition by ${partition})`);
    }
  }
  return `
        SELECT ${sliceColumns.join(', ')}
        FROM ${tableName}
        GROUP BY ${sliceGroupBy.join(', ')}
    `;
}