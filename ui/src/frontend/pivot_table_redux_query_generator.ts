export interface Table {
  name: string;
  columns: string[];
}

export const sliceTable = {
  name: 'slice',
  columns: ['type', 'ts', 'dur', 'category', 'name']
};

export const tables: Table[] = [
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

console.log(joins);

export class QueryGeneratorError extends Error {}

export function generateQuery(
    selectedPivots: Map<string, Set<string>>,
    selectedAggregations: Set<string>,
    argumentPivots: Set<string>): string {
  if (selectedAggregations.size === 0) {
    throw new QueryGeneratorError('No aggregations selected');
  }

  const sliceGroupBy = [];
  const sliceColumns = [];
  const sliceGroups = selectedPivots.get('slice');
  if (sliceGroups === undefined) {
    throw new QueryGeneratorError('should not happen');
  }
  for (const sliceGroup of sliceGroups) {
    if (selectedAggregations.has(sliceGroup)) {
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

  for (const agg of selectedAggregations.values()) {
    for (let p = 1; p <= sliceGroupBy.length; p++) {
      const partition = sliceGroupBy.slice(0, p).join(', ');
      sliceColumns.push(`SUM(${agg}) over (partition by ${partition})`);
    }
  }
  return `
        SELECT ${sliceColumns.join(', ')}
        FROM slice
        GROUP BY ${sliceGroupBy.join(', ')}
    `;
}