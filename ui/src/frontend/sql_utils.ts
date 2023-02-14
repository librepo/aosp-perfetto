export interface SQLConstraints {
      where?: string[];
  orderBy?: string[];
  descOrder?: boolean;
  limit?: number;
}

export function constraintsToString(c: SQLConstraints): string {
  const result: string[] = [];
  if (c.where && c.where.length > 0) {
    result.push(`WHERE ${c.where.join(' and ')}`);
  }
  if (c.orderBy && c.orderBy.length > 0) {
    result.push(
        `ORDER BY ${c.orderBy.join(', ')} ${c.descOrder ? ' DESC' : ''}`);
  }
  if (c.limit) {
    result.push(`LIMIT ${c.limit}`);
  }
  return result.join('\n');
}
