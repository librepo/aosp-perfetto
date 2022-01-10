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

export function generateQuery(
    selectedPivots: Map<string, Set<string>>,
    selectedAggregations: Set<string>): [string, boolean] {
  if (selectedAggregations.size === 0) {
    return ['No aggregations selected', false];
  }

  const sliceGroupBy = ['track_id'];
  const sliceColumns = ['track_id'];
  const sliceGroups = selectedPivots.get('slice');
  if (sliceGroups === undefined) {
    throw Error('should not happen');
  }
  for (const sliceGroup of sliceGroups) {
    if (selectedAggregations.has(sliceGroup)) {
      return [`Both aggregation and pivot has slice.${sliceGroup}`, false];
    }
    sliceColumns.push(sliceGroup);
    sliceGroupBy.push(sliceGroup);
  }

  for (const agg of selectedAggregations.values()) {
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