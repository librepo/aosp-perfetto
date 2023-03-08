// Copyright (C) 2023 The Android Open Source Project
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

import {EngineProxy} from './engine';
import {STR, NUM} from './query_result';

// EventSet - an abstraction to power 90% of ui.perfetto.dev features.

// Following usecases:
// - Single selection
// - Multi selection
// - Area selection
// - Subtrack selection
// - Search
// - Pivoting
// - Aggregation

// For all of those want to be able to:
// - Iterate
// - Pivot
// - Count
// - Test for containment

// An EventSet is an:
// - ordered
// - immutable
// - deferred
// - subset
// of all events in the trace.
// Breaking those down a bit

// What can you do with an EventSet?
// First the 'cheap' operations. These are quick (read synchronous,
// can not do any queries) operations which produce a new EventSet:
// - Union
// - Intersect
// - Sort
// - Filter
// Next the expensive operations. These are async and devolve into doing
// actual queries under the hood:
// - Count
// - IsEmpty
// - Materialise
// - 

// Notes on naming in the file:
// NaiveFoo -  Foo implements it's business logic in TypeScript rather
//             than constructing a SQL query.

// Expr
// Filter
// Sort
// {Bin,}Op

// TODONE:
// - pure js track
// - scroll list
// - test materialise concreate
// - offset limit?
// - combine equal tables
// - ignore unknown keys
// - select text
// - in operator
// - joining thread & process
// - EventSet from sql view?

// TODO:
// - tab view debug view of EventSet
// - pivot support
// - pivot tab
// - true vs. 1 & 0 vs. false in expression

// TOLATER:
// - search
// - multiple selection
// - fancy search
// - comments in this file
// - optimisation to look at parent table?
// - test materialise concreate happy path
// - too many brackets
// - get keys tests
// - actually reflection on the tables
// - regex in expr?
// - Args?
// - in operator tests
// - join track tables?
// - presentation
//    - slides
// - chart

// Open questions:
// - flows?
// - trees/objects?

interface QueryPlanJoin {
  table: string,
  condition: string,
}

interface QueryPlan {
  // Table the query starts from.
  mainTable: string;

  // Mapping from column names to key names.
  columnToKey: Map<string, string>;

  // Tables we need to join with.
  joins: QueryPlanJoin[];
}

interface TableInfo {
  name: string;
  parent?: TableInfo;
  columns: ColumnInfo[];
}

interface ColumnInfo {
  name: string;
}

interface DatabaseInfo {
  tables: TableInfo[];
}

class DatabaseSchema {
  private info: DatabaseInfo;
  private tableToColumns: Map<string, Set<string>>;

  constructor(info: DatabaseInfo) {
    this.info = info;
    this.tableToColumns = new Map();
    for (const tableInfo of this.info.tables) {
      const columns = new Set(tableInfo.columns.map(c => c.name));
      this.tableToColumns.set(tableInfo.name, columns);
    }
  }

  async getAvailableKeys(engine: EngineProxy, eventTable: string): Promise<Set<string>> {
    const columns = this.tableToColumns.get(eventTable);
    if (columns === undefined) {
      const temporaryColumns = await getColumns(engine, eventTable);
      return new Set(temporaryColumns.map((c: ColumnInfo) => c.name));
    }

    const keys = new Set(columns);

    if (keys.has('utid')) {
      const threadKeys = this.tableToColumns.get('thread')!;
      for (const key of threadKeys) {
        keys.add(`thread.${key}`);
      }
    }

    // TODO(hjd): Remove prototype hack:
    if (keys.has('upid') || keys.has('utid')) {
      const processKeys = this.tableToColumns.get('process')!;
      for (const key of processKeys) {
        keys.add(`process.${key}`);
      }
    }

    return keys;
  }

  async getQueryPlan(engine: EngineProxy, eventTable: string, keys: string[]): Promise<QueryPlan> {
    const columns = this.tableToColumns.get(eventTable);

    if (columns === undefined) {
      const columnToKey = new Map<string, string>();
      const temporaryColumns = await getColumns(engine, eventTable);
      for (const column of temporaryColumns) {
        if (keys.includes(column.name)) {
          columnToKey.set(column.name, column.name);
        }
      }
      return {
        mainTable: eventTable,
        columnToKey,
        joins: [],
      };
    }

    const mainKeys = keys.filter(k => columns.has(k));

    const requestsThreadJoin = keys.some((k) => k.startsWith('thread.'));
    const joinWithThread = requestsThreadJoin && columns.has('utid');

    const requestsProcessJoin = keys.some((k) => k.startsWith('process.'));
    // TODO(hjd): Remove prototype hack:
    const joinWithProcess = requestsProcessJoin && (columns.has('upid') || columns.has('utid'));

    const useFullColumnName = joinWithThread;

    const columnToKey = new Map<string, string>();
    for (const key of mainKeys) {
      const columnName = useFullColumnName ? `${eventTable}.${key}` : key;
      columnToKey.set(columnName, key);
    }

    const joins: QueryPlanJoin[] = [];

    if (joinWithThread) {
      for (const key of keys) {
        // TODO(hjd): Remove prototype hack: should remove unknown keys here.
        if (key.startsWith('thread.')) {
          columnToKey.set(key, key);
        }
      }
      joins.push({
        table: 'thread',
        condition: 'using(utid)',
      });
    }

    if (joinWithProcess) {
      for (const key of keys) {
        // TODO(hjd): Remove prototype hack: should remove unknown keys here.
        if (key.startsWith('process.')) {
          columnToKey.set(key, key);
        }
      }
      joins.push({
        table: 'process',
        condition: 'using(upid)',
      });
    }

    return {
      mainTable: eventTable,
      columnToKey,
      joins,
    };
  }
}

const CACHED_SCHEMAS = new WeakMap<EngineProxy, DatabaseSchema>();
async function getSchema(engine: EngineProxy): Promise<DatabaseSchema> {
  const schema = CACHED_SCHEMAS.get(engine);
  if (schema === undefined) {
    const newSchema = await reflectTables(engine);
    CACHED_SCHEMAS.set(engine, newSchema);
    return newSchema;
  }
  return schema;
}

async function getColumns(engine: EngineProxy, table: string): Promise<ColumnInfo[]> {
  const result = await engine.query(`PRAGMA table_info(${table});`);
  const it = result.iter({
    name: STR,
  });
  const columns = [];
  for (; it.valid(); it.next()) {
    columns.push({
      name: it['name']
    });
  }
  return columns;
}

async function reflectTables(engine: EngineProxy): Promise<DatabaseSchema> {
  const tables: TableInfo[] = [];
  const database: DatabaseInfo = {
    tables,
  };

  tables.push({
    name: 'sched',
    columns: await getColumns(engine, 'sched'),
  });

  tables.push({
    name: 'thread_state',
    columns: await getColumns(engine, 'thread_state'),
  });

  tables.push({
    name: 'slice',
    columns: await getColumns(engine, 'slice'),
  });

  tables.push({
    name: 'annotation_slice',
    columns: await getColumns(engine, 'annotation_slice'),
  });

  tables.push({
    name: 'counter',
    columns: await getColumns(engine, 'counter'),
  });

  tables.push({
    name: 'annotation_counter',
    columns: await getColumns(engine, 'annotation_counter'),
  });

  tables.push({
    name: 'thread',
    columns: await getColumns(engine, 'thread'),
  });

  tables.push({
    name: 'process',
    columns: await getColumns(engine, 'process'),
  });

  return new DatabaseSchema(database);
}

type Primative = null|string|boolean|number;

export type Event = {
  readonly id: string;
  readonly [key: string]: Primative;
};

function
union<T>(xs: Set<T>, ys: Set<T>): Set<T> {
  if (xs.size === 0) {
    return ys;
  }
  if (ys.size === 0) {
    return xs;
  }
  const result = new Set<T>();
  for (const x of xs) {
    result.add(x);
  }
  for (const y of ys) {
    result.add(y);
  }
  return result;
}

function intersect<T>(xs: Set<T>, ys: Set<T>): Set<T> {
  if (xs.size === 0) {
    return xs;
  }
  if (ys.size === 0) {
    return ys;
  }
  const result = new Set<T>();
  for (const x of xs) {
    if (ys.has(x)) {
      result.add(x);
    }
  }
  return result;
}

function isEqualSet<T>(xs: Set<T>, ys: Set<T>): boolean {
  if (xs === ys) {
    return true;
  }
  if (xs.size !== ys.size) {
    return false;
  }
  for (const x of xs) {
    if (!ys.has(x)) {
      return false;
    }
  }
  return true;
}

interface Expr {
  buildQueryFragment(binding: Map<string, string>): string;
  execute(event: Event): Primative;
  freeVariables(): Set<string>;
}

class InStr implements Expr {
  readonly left: Expr;
  readonly right: Expr;

  constructor(left: Expr, right: Expr) {
    this.left = left;
    this.right = right;
  }

  buildQueryFragment(binding: Map<string, string>): string {
    const a = this.left.buildQueryFragment(binding);
    const b = this.right.buildQueryFragment(binding);
    return `(instr(${a}, ${b}))`;
  }

  execute(event: Event): Primative {
    const a = this.left.execute(event);
    const b = this.right.execute(event);
    if (a === null || b === null) {
      return null;
    }
    return coerceToString(a).indexOf(coerceToString(b)) + 1;
  }

  freeVariables(): Set<string> {
    const a = this.left.freeVariables();
    const b = this.right.freeVariables();
    return union(a, b);
  }
}

abstract class BinOp implements Expr {
  readonly left: Expr;
  readonly right: Expr;

  constructor(left: Expr, right: Expr) {
    this.left = left;
    this.right = right;
  }

  buildQueryFragment(binding: Map<string, string>): string {
    const a = this.left.buildQueryFragment(binding);
    const b = this.right.buildQueryFragment(binding);
    const op = this.sqlOp();
    return `(${a} ${op} ${b})`;
  }

  execute(event: Event): Primative {
    const a = this.left.execute(event);
    const b = this.right.execute(event);
    return this.evaluate(a, b);
  }

  freeVariables(): Set<string> {
    const a = this.left.freeVariables();
    const b = this.right.freeVariables();
    return union(a, b);
  }

  abstract sqlOp(): string;
  abstract evaluate(lhs: Primative, rhs: Primative): Primative;
}

class Le extends BinOp implements Expr {
  sqlOp(): string {
    return '<=';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! <= rhs!;
  }
}

class Lt extends BinOp implements Expr {
  sqlOp(): string {
    return '<';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! < rhs!;
  }
}

class Ge extends BinOp implements Expr {
  sqlOp(): string {
    return '>=';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! >= rhs!;
  }
}

class Gt extends BinOp implements Expr {
  sqlOp(): string {
    return '>';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! > rhs!;
  }
}

class Eq extends BinOp implements Expr {
  sqlOp(): string {
    return '=';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs === rhs;
  }
}

class And extends BinOp implements Expr {
  sqlOp(): string {
    return 'AND';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs && rhs;
  }
}

class Or extends BinOp implements Expr {
  sqlOp(): string {
    return 'OR';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs || rhs;
  }
}

class Ne extends BinOp implements Expr {
  sqlOp(): string {
    return '!=';
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs !== rhs;
  }
}

class Var implements Expr {
  readonly name: string;

  constructor(name: string) {
    this.name = name;
  }

  buildQueryFragment(binding: Map<string, string>): string {
    // TODO wrap?
    return binding.get(this.name)!;
  }

  execute(event: Event): Primative {
    return event[this.name]!;
  }

  freeVariables(): Set<string> {
    return new Set<string>([this.name]);
  }
}

class Constant implements Expr {
  readonly value: Primative;

  constructor(value: Primative) {
    this.value = value;
  }

  buildQueryFragment(_: Map<string, string>): string {
    const value = this.value;
    if (value === null) {
      return 'NULL';
    } else if (typeof value === 'string') {
      return `'${value}'`;
    } else if (typeof value === 'boolean') {
      return value ? 'TRUE' : 'FALSE';
    } else {
      return `${value}`;
    }
  }

  execute(_: Event): Primative {
    return this.value;
  }

  freeVariables(): Set<string> {
    return new Set<string>();
  }
}

// A filter is just an expression (normally boolean):
type Filter = Expr;

export enum Direction {
  Ascending = 1,
  Descending = 2,
}

// A sort is an expression plus a direction:
export interface Sort {
  direction: Direction;
  expression: Expr;
}

export enum AggregationFunction {
  Count = 'COUNT',
  Sum = 'SUM',
  Min = 'MIN',
  Max = 'MAX',
}

export interface Aggregation {
  key: string;
  func: AggregationFunction;
  direction?: Direction;
}

function primativeToRank(p: Primative) {
  if (p === null) {
    return 0;
  } else if (typeof p === 'string') {
    return 2;
  } else {
    return 1;
  }
}

// Convert an expression into a sort style comparison function.
// Exported for testing.
export function cmpFromExpr(expr: Expr): (l: Event, r: Event) => number {
  return (l: Event, r: Event) => {
    const lhs = expr.execute(l);
    const rhs = expr.execute(r);
    const lhsRank = primativeToRank(lhs);
    const rhsRank = primativeToRank(rhs);
    if (lhsRank < rhsRank) {
      return -1;
    } else if (lhsRank > rhsRank) {
      return 1;
    } else {
      // Double eqauls on purpose so 0 == false and 1 == true are true
      if (lhs == rhs) {
        return 0;
      } else if (lhs! < rhs!) {
        return -1;
      } else {
        return 1;
      }
    }
  };
}

// Convert a 'sort' into a sort() style comparison function.
// Exported for testing.
export function cmpFromSort(sort: Sort): (l: Event, r: Event) => number {
  const cmp = cmpFromExpr(sort.expression);
  if (sort.direction === Direction.Ascending) {
    return cmp;
  } else {
    return (l: Event, r: Event) => -cmp(l, r);
  }
}

function freeVariablesFromFilters(keys: undefined|string[], filters: Filter[]): Set<string> {
  const result = new Set<string>();
  if (keys) {
    for (const k of keys) {
      result.add(k);
    }
  }

  for (const filter of filters) {
    for (const variable of filter.freeVariables()) {
      result.add(variable);
    }
  }
  return result;
}

function freeVariablesFromSorts(keys: undefined|string[], sorts: Sort[]): Set<string> {
  const result = new Set<string>();
  if (keys) {
    for (const k of keys) {
      result.add(k);
    }
  }

  for (const sort of sorts) {
    for (const variable of sort.expression.freeVariables()) {
      result.add(variable);
    }
  }
  return result;
}

function andFilters(filters: Filter[]): Filter {
  if (filters.length > 0) {
    let expr = filters[0];
    for (let i=1; i<filters.length; ++i) {
      expr = or(expr, filters[i]);
    }
    return expr;
  } else {
    return c(true);
  }
}

function combineFilters(parents: SqlEventSet[]): Filter[] {
  if (parents.length > 0) {
    let expr = andFilters(parents[0].filters);
    for (let i=1; i<parents.length; ++i) {
      const filters = parents[i].filters;
      if (filters.length === 0) {
        return [];
      }
      expr = or(expr, andFilters(filters));
    }
    return [expr];
  } else {
    return [];
  }
}

function applyLimitOffset(events: Event[], limit?: number, offset?: number): Event[] {
  const actualOffset = offset === undefined ? 0 : offset;
  const actualEnd = limit === undefined ? events.length : actualOffset + limit;
  const shouldSlice = actualOffset !== 0 || actualEnd !== events.length;
  return shouldSlice ? events.slice(actualOffset, actualEnd) : events;
}

function coerceToString(p: Primative): string {
  if (typeof p === 'string') {
    return p;
  } else if (p === null) {
    return '';
  } else {
    return String(p);
  }
}

// An EventSet is an:
// - ordered
// - immutable
// - subset
// of events in the trace.
export interface EventSet {
  // Methods for refining the set.
  // Note: these are all synchronous - we expect the cost (and hence
  // any asynchronous queries) to be deferred to analysis time.
  filter(...filters: Filter[]): EventSet;
  sort(...sorts: Sort[]): EventSet;
  union(other: EventSet): EventSet;
  intersect(other: EventSet): EventSet;

  // Methods for analysing the set.
  // Note: these are all asynchronous - it's expected that these will
  // often have to do queries.
  count(): Promise<number>;
  isEmpty(): Promise<boolean>;
  materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet>;
  getKeys(): Promise<Set<string>>;
  pivot(groupByKeys: string[], aggregates: Aggregation[]): Promise<Primative[][]>;
}

interface UnionEventSet extends EventSet {
  readonly parents: EventSet[];
  readonly isUnion: true;
  create(...selections: EventSet[]): UnionEventSet
}

interface IntersectionEventSet extends EventSet {
  readonly parents: EventSet[];
  readonly isIntersection: true;
  create(...selections: EventSet[]): IntersectionEventSet;
}

interface FilterEventSet extends EventSet {
  readonly parent: EventSet;
  readonly filters: Filter[];
  readonly isFilter: true;
}

interface SortEventSet extends EventSet {
  readonly parent: EventSet;
  readonly sorts: Sort[];
  readonly isSort: true;
}

// Optimisation
abstract class OptimisingEventSet implements EventSet {
  filter(...filters: Filter[]): EventSet {
    const result = new NaiveFilterEventSet(this, filters);
    const optimised = optimise(result);
    return optimised;
  }

  sort(...sorts: Sort[]): EventSet {
    const result = new NaiveSortEventSet(this, sorts);
    const optimised = optimise(result);
    return optimised;
  }

  union(other: EventSet): EventSet {
    const result = new NaiveUnionEventSet(this, other);
    const optimised = optimise(result);
    return optimised;
  }

  intersect(other: EventSet): EventSet {
    const result = new NaiveIntersectionEventSet(this, other);
    const optimised = optimise(result);
    return optimised;
  }

  abstract count(): Promise<number>;
  abstract isEmpty(): Promise<boolean>;
  abstract materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet>;
  abstract getKeys(): Promise<Set<string>>;
  abstract pivot(groupByKeys: string[], aggregates: Aggregation[]): Promise<Primative[][]>;
}

export class ConcreteEventSet extends OptimisingEventSet implements EventSet {
  readonly isConcreteEventSet = true;
  readonly keys: Set<string>;
  readonly events: Event[];

  static create(events: Event[]): ConcreteEventSet {
    const keys = new Set<string>();
    for (const e of events) {
      for (const k of Object.keys(e)) {
        keys.add(k);
      }
    }
    return new ConcreteEventSet(keys, events);
  }

  static from(keys: undefined|string[], events: Event[]): ConcreteEventSet {
    const actualKeys = new Set(keys === undefined ? [] : keys);
    actualKeys.add('id');
    return new ConcreteEventSet(actualKeys, events);
  }

  constructor(keys: Set<string>, events: Event[]) {
    super();
    this.events = events;
    this.keys = keys;
  }

  count(): Promise<number> {
    return Promise.resolve(this.events.length);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(this.events.length === 0);
  }

  materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    const actualKeys = new Set(keys === undefined ? ['id'] : keys);
    const actualOffset = offset === undefined ? 0 : offset;
    const actualEnd = limit === undefined ? this.events.length : actualOffset + limit;

    const shouldFilter = !isEqualSet(this.keys, actualKeys);
    const shouldSlice = actualOffset !== 0 || actualEnd !== this.events.length;

    if (!shouldFilter && !shouldSlice) {
      return Promise.resolve(this);
    }

    let events = this.events;

    if (shouldFilter) {
      this.events.map((e) => {
        const result: any = {};
        for (const k of actualKeys) {
          result[k] = e[k];
        }
        return result as Event;
      });
    }

    if (shouldSlice) {
      events = this.events.slice(actualOffset, actualEnd);
    }

    return Promise.resolve(new ConcreteEventSet(actualKeys, events));
  }

  getKeys(): Promise<Set<string>> {
    return Promise.resolve(this.keys);
  }

  pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

interface QueryFragmentArgs {
  shouldOrder?: boolean;
  offset?: number;
  limit?: number;
}

export class SqlEventSet extends OptimisingEventSet implements EventSet {
  readonly isSqlEventSet = true;
  readonly engine: EngineProxy;
  readonly table: string;
  readonly filters: Filter[];
  readonly sorts: Sort[];

  static all(engine: EngineProxy, table: string): SqlEventSet {
    return new SqlEventSet(engine, table, [], []);
  }

  constructor(engine: EngineProxy, table: string, filters: Filter[], sorts: Sort[]) {
    super();
    this.engine = engine;
    this.filters = filters;
    this.sorts = sorts;
    this.table = table;
  }

  private async buildQueryFragment(keys: string[], args: QueryFragmentArgs): Promise<string> {
    const schema = await getSchema(this.engine);
    const plan = await schema.getQueryPlan(this.engine, this.table, keys);
    const mainTable = plan.mainTable;

    let selectClause = '*';
    if (keys.length > 0) {
      const selectFragments = [];
      for (const [column, key] of plan.columnToKey.entries()) {
        selectFragments.push(`${column} AS '${key}'`);
      }
      if (!plan.columnToKey.has('id')) {
        selectFragments.push(`ROW_NUMBER() OVER () AS 'id'`);
      }
      selectClause = selectFragments.join(', ');
    }

    const whereFragments = [];
    for (const filter of this.filters) {
      const freeVariables = filter.freeVariables();
      const binding = new Map<string, string>();
      for (const name of freeVariables) {
        binding.set(name, name);
      }
      whereFragments.push(filter.buildQueryFragment(binding));
    }

    let whereClause = '';
    if (whereFragments.length > 0) {
      whereClause = ' WHERE ' + whereFragments.join(' AND ');
    }

    const orderFragments = [];
    if (args.shouldOrder) {
      for (const sort of this.sorts) {
        const freeVariables = sort.expression.freeVariables();
        const binding = new Map<string, string>();
        for (const name of freeVariables) {
          binding.set(name, name);
        }
        const direction = sort.direction === Direction.Ascending ? 'ASC' : 'DESC';
        const expression = sort.expression.buildQueryFragment(binding);
        orderFragments.push(`${expression} ${direction}`);
      }
    }

    let joinClause = '';
    if (plan.joins.length > 0) {
      for (const join of plan.joins) {
        joinClause = joinClause + ` LEFT JOIN ${join.table} ${join.condition}`;
      }
    }

    let orderClause = '';
    if (orderFragments.length > 0) {
      orderClause = ' ORDER BY ' + orderFragments.reverse().join(', ');
    }

    let limitClause = '';
    if (args.limit !== undefined) {
      limitClause = ` LIMIT ${args.limit}`;
    }

    let offsetClause = '';
    if (args.offset !== undefined && args.offset > 0) {
      offsetClause = ` OFFSET ${args.offset}`;
    }

    return `SELECT ${selectClause} FROM ${mainTable}${joinClause}${whereClause}${orderClause}${limitClause}${offsetClause}`;
  }

  async count(): Promise<number> {
    const fragment = await this.buildQueryFragment([], {});
    const query = `
      SELECT COUNT(1) as cnt FROM (${fragment});
    `;
    const result = await this.engine.query(query);
    const count = result.firstRow({cnt: NUM}).cnt;
    return count;
  }

  async isEmpty(): Promise<boolean> {
    const fragment = await this.buildQueryFragment([], {});
    const query = `
      SELECT 1 as hasAtLeastOneRow FROM (${fragment}) LIMIT 1;
    `;
    const result = await this.engine.query(query);
    return !result.iter({}).valid();
  }

  async materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    const queryKeys = keys === undefined ? [] : keys;
    if (!queryKeys.includes('id')) {
      queryKeys.push('id');
    }

    const query = await this.buildQueryFragment(queryKeys, {
      shouldOrder: true,
      offset,
      limit,
    });
    const result = await this.engine.query(query);
    const it = result.iter({});
    const events = [];
    for (; it.valid(); it.next()) {
      events.push(it.clone() as Event);
    }
    return Promise.resolve(ConcreteEventSet.create(events));
  }

  async getKeys(): Promise<Set<string>> {
    const schema = await getSchema(this.engine);
    return await schema.getAvailableKeys(this.engine, this.table);
  }

  async pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }

}

// Implements filter of a parent set using TypeScript.
class NaiveFilterEventSet extends OptimisingEventSet implements FilterEventSet {
  readonly isFilter = true;
  readonly parent: EventSet;
  readonly filters: Filter[];

  constructor(parent: EventSet, filters: Filter[]) {
    super();
    this.parent = parent;
    this.filters = filters;
  }

  async count(): Promise<number> {
    const keys = Array.from(freeVariablesFromFilters(undefined, this.filters));
    const concreateParent = await this.parent.materialise(keys);
    const events = concreateParent.events;
    let total = 0;
    for (const e of events) {
      if (this.filters.every(f => f.execute(e))) {
        total += 1;
      }
    }
    return total;
  }

  async isEmpty(): Promise<boolean> {
    const keys = Array.from(freeVariablesFromFilters(undefined, this.filters));
    const concreateParent = await this.parent.materialise(keys);
    const events = concreateParent.events;
    for (const e of events) {
      if (this.filters.every(f => f.execute(e))) {
        return false;
      }
    }
    return true;
  }

  async materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    const combined = freeVariablesFromFilters(keys, this.filters);
    const concreateParent = await this.parent.materialise(Array.from(combined));
    let events = concreateParent.events;
    for (const filter of this.filters) {
      events = events.filter(e => filter.execute(e));
    }
    // TODO(hjd): test filter down keys here?
    return (new ConcreteEventSet(combined, events)).materialise(keys, offset, limit);
  }

  getKeys(): Promise<Set<string>> {
    return this.parent.getKeys();
  }

  async pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

// Implements sort of a parent set using TypeScript.
class NaiveSortEventSet extends OptimisingEventSet implements SortEventSet {
  readonly parent: EventSet;
  readonly sorts: Sort[]
  readonly isSort = true;

  constructor(parent: EventSet, sorts: Sort[]) {
    super();
    this.parent = parent;
    this.sorts = sorts;
  }

  count(): Promise<number> {
    console.log(this.sorts);
    return this.parent.count();
  }

  isEmpty(): Promise<boolean> {
    return this.parent.isEmpty();
  }

  async materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    const combined = freeVariablesFromSorts(keys, this.sorts);
    const result = await this.parent.materialise(Array.from(combined));
    const events = result.events.slice();

    // TODO(hjd): Should we do this in reverse?
    for (const sort of this.sorts) {
      events.sort(cmpFromSort(sort));
    }

    // TODO(hjd): test filter down keys here?
    return (new ConcreteEventSet(combined, events)).materialise(keys, offset, limit);
  }

  getKeys(): Promise<Set<string>> {
    return this.parent.getKeys();
  }

  pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

// Implements union of N parents set using TypeScript.
export class NaiveUnionEventSet extends OptimisingEventSet implements
    UnionEventSet {
  readonly isUnion = true;
  readonly parents: EventSet[];

  constructor(...selections: EventSet[]) {
    super();
    this.parents = selections;
  }

  create(...selections: EventSet[]): NaiveUnionEventSet {
    return new NaiveUnionEventSet(...selections);
  }

  async count(): Promise<number> {
    // TODO(hjd): fix
    const materialised = await this.materialise();
    return await materialised.count();
  }

  async isEmpty(): Promise<boolean> {
    const promises = this.parents.map(p => p.isEmpty());
    const isEmpties = await Promise.all(promises);
    for (const empty of isEmpties) {
      if (!empty) {
        return false;
      }
    }
    return true;
  }

  async materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    const promises = this.parents.map(p => p.materialise(keys));
    const materialisedParents = await Promise.all(promises);
    const seen = new Set<string>();
    let events = [];
    // TODO(hjd): Should do this in two fast passes.
    // TODO(hjd): Should do using sorting?
    for (const parent of materialisedParents) {
      for (const e of parent.events) {
        if (!seen.has(e.id)) {
          events.push(e);
          seen.add(e.id);
        }
      }
    }
    events = applyLimitOffset(events, limit, offset);
    return ConcreteEventSet.from(keys, events);
  }

  async getKeys(): Promise<Set<string>> {
    const promises = this.parents.map(p => p.getKeys());
    const parents = await Promise.all(promises);
    let keys = new Set<string>();
    for (const p of parents) {
      // TODO(hjd): unionInto?
      keys = union(keys, p);
    }
    return keys;
  }

  pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

export class NaiveIntersectionEventSet extends OptimisingEventSet implements
    IntersectionEventSet {
  readonly parents: EventSet[];
  readonly isIntersection = true;

  constructor(...selections: EventSet[]) {
    super();
    this.parents = selections;
  }

  create(...selections: EventSet[]): NaiveIntersectionEventSet {
    return new NaiveIntersectionEventSet(...selections);
  }

  count(): Promise<number> {
    // TODO(hjd): fix
    return Promise.resolve(0);
  }

  async isEmpty(): Promise<boolean> {
    const promises = this.parents.map(p => p.isEmpty());
    const isEmpties = await Promise.all(promises);
    for (const empty of isEmpties) {
      if (empty) {
        return true;
      }
    }
    // TODO(): this seems wrong
    return isEmpties.length > 0;
  }

  async materialise(keys?: string[], offset?: number, limit?: number): Promise<ConcreteEventSet> {
    if (this.parents.length === 0) {
      return ConcreteEventSet.create([]);
    }

    const parents = this.parents.slice();
    const firstParent = parents.pop()!;

    const promises = parents.map(p => p.materialise());
    // We don't need to append id to keys here. firstParent must do so
    // anyway.
    const firstPromise = firstParent.materialise(keys);

    const materialised = await Promise.all(promises);
    const firstMaterialised = await firstPromise;

    let ids = new Set<string>();
    for (const e of firstMaterialised.events) {
      ids.add(e.id);
    }
    for (const m of materialised) {
      const newIds = new Set<string>();
      for (const e of m.events) {
        newIds.add(e.id);
      }
      ids = intersect(ids, newIds);
    }

    let events = firstMaterialised.events.filter((e: Event) => ids.has(e.id));
    events = applyLimitOffset(events, limit, offset);
    return ConcreteEventSet.from(keys, events);
  }

  async getKeys(): Promise<Set<string>> {
    const promises = this.parents.map(p => p.getKeys());
    const parents = await Promise.all(promises);
    let keys = new Set<string>();
    for (const p of parents) {
      // TODO(hjd): unionInto?
      keys = union(keys, p);
    }
    return keys;
  }

  pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

export class EmptyEventSet extends OptimisingEventSet implements EventSet {
  readonly isEmptyEventSet = true;

  constructor() {
    super();
  }

  static get(): EmptyEventSet {
    return emptyEventSet;
  }

  count(): Promise<number> {
    return Promise.resolve(0);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(true);
  }

  async materialise(_keys?: string[], _offset?: number, _limit?: number): Promise<ConcreteEventSet> {
    return Promise.resolve(ConcreteEventSet.create([]));
  }

  getKeys(): Promise<Set<string>> {
    return Promise.resolve(new Set());
  }

  pivot(_groupByKeys: string[], _aggregates: Aggregation[]): Promise<Primative[][]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

export const emptyEventSet = new EmptyEventSet();

export function isEmptyEventSet(s: EventSet|EmptyEventSet): s is EmptyEventSet {
  return (s as EmptyEventSet).isEmptyEventSet;
}

export function isConcreteEventSet(s: EventSet|
                                   EmptyEventSet): s is ConcreteEventSet {
  return (s as ConcreteEventSet).isConcreteEventSet;
}

function isUnionEventSet(s: EventSet|UnionEventSet): s is UnionEventSet {
  return (s as UnionEventSet).isUnion &&
      Array.isArray((s as UnionEventSet).parents);
}

function isIntersectionEventSet(s: EventSet|IntersectionEventSet):
    s is IntersectionEventSet {
  return (s as IntersectionEventSet).isIntersection &&
      Array.isArray((s as IntersectionEventSet).parents);
}

function isFilterEventSet(s: EventSet|FilterEventSet): s is FilterEventSet {
  return (s as FilterEventSet).isFilter &&
      Array.isArray((s as FilterEventSet).filters);
}

function isSortEventSet(s: EventSet|FilterEventSet): s is SortEventSet {
  return (s as SortEventSet).isSort &&
      Array.isArray((s as SortEventSet).sorts);
}

function isSqlEventSet(s: EventSet|SqlEventSet): s is SqlEventSet {
  return (s as SqlEventSet).isSqlEventSet;
}

function isArrayOf<P, Q>(
    predicate: (o: P|Q) => o is P, xs: (P|Q)[]): xs is P[] {
  return xs.every(predicate);
}

function shallowEquals<T>(a: T[], b: T[]): boolean {
  if (a.length !== b.length) {
    return false;
  }
  for (let i = 0; i < a.length; ++i) {
    if (a[i] !== b[i]) {
      return false;
    }
  }
  return true;
}

// Exported for testing.
export function optimise(selection: EventSet): EventSet {
  // Empty selection can't be futher optimised.
  if (isEmptyEventSet(selection)) {
    return selection;
  }

  if (isConcreteEventSet(selection)) {
    // A concrete selection with zero elements is the empty selection.
    if (selection.events.length === 0) {
      return EmptyEventSet.get();
    }
    // ...but otherwise can not be optimised further.
    return selection;
  }

  if (isUnionEventSet(selection)) {
    let newParents = selection.parents.slice();

    // Empty sets don't contribute to the union.
    newParents = newParents.filter(p => p !== emptyEventSet);

    // union([]) is empty.
    if (newParents.length === 0) {
      return EmptyEventSet.get();
    }

    // union([a]) is a.
    if (newParents.length === 1) {
      return newParents[0];
    }

    // TODO(hjd): Union([a, a]) === a but maybe not worth optimising.

    // The union of concrete sets is a concrete set with all the events
    // in.
    if (isArrayOf(isConcreteEventSet, newParents)) {
      // TODO(hjd): Should do this in two fast passes.
      const seen = new Set<string>();
      const events = [];
      for (const p of newParents) {
        for (const e of p.events) {
          if (!seen.has(e.id)) {
            events.push(e);
            seen.add(e.id);
          }
        }
      }
      return ConcreteEventSet.create(events);
    }

    if (isArrayOf(isSqlEventSet, newParents)) {
      const parent = newParents[0];
      const table = parent.table;
      const engine = parent.engine;
      // TODO(): is proxy so not pointer ===
      //const isSameEngine = newParents.every((p) => p.engine === engine);
      const isSameTable = newParents.every((p) => p.table === table);
      if (newParents.length > 0 && isSameTable) {
        const filters = combineFilters(newParents);
        // union discards sorting.
        return new SqlEventSet(engine, table, filters, []);
      }
    }

    if (shallowEquals(newParents, selection.parents)) {
      return selection;
    } else {
      return selection.create(...newParents);
    }
  }

  if (isIntersectionEventSet(selection)) {
    // For any x: intersect([x, 0]) is 0
    for (const parent of selection.parents) {
      if (parent === emptyEventSet) {
        return emptyEventSet;
      }
    }
    return selection;
  }

  if (isFilterEventSet(selection)) {
    const parent = selection.parent;

    if (isEmptyEventSet(parent)) {
      return EmptyEventSet.get();
    }

    if (isSqlEventSet(parent)) {
      const filters = parent.filters.concat(selection.filters);
      return new SqlEventSet(parent.engine, parent.table, filters, parent.sorts);
    }
  }

  if (isSortEventSet(selection)) {
    const parent = selection.parent;

    if (isEmptyEventSet(parent)) {
      return EmptyEventSet.get();
    }

    if (isSqlEventSet(parent)) {
      const sorts = parent.sorts.concat(selection.sorts);
      return new SqlEventSet(parent.engine, parent.table, parent.filters, sorts);
    }
  }

  return selection;
}

export function eq(left: Expr, right: Expr): Eq {
  return new Eq(left, right);
}
export function ne(left: Expr, right: Expr): Ne {
  return new Ne(left, right);
}

export function gt(left: Expr, right: Expr): Gt {
  return new Gt(left, right);
}

export function ge(left: Expr, right: Expr): Ge {
  return new Ge(left, right);
}

export function lt(left: Expr, right: Expr): Lt {
  return new Lt(left, right);
}

export function le(left: Expr, right: Expr): Le {
  return new Le(left, right);
}

export function and(left: Expr, right: Expr): And {
  return new And(left, right);
}

export function or(left: Expr, right: Expr): Or {
  return new Or(left, right);
}

export function c(value: Primative): Constant {
  return new Constant(value);
}

export function v(name: string): Var {
  return new Var(name);
}

export function asc(expression: Expr): Sort {
  return {
    direction: Direction.Ascending,
    expression,
  };
}

export function desc(expression: Expr): Sort {
  return {
    direction: Direction.Descending,
    expression,
  };
}

export function instr(l: Expr, r: Expr): Expr {
  return new InStr(l, r);
}

// Expose all this in Devtools to allow for easy debugging:
declare global {
  interface Window {
    SqlEventSet: typeof SqlEventSet;
    EmptyEventSet: typeof EmptyEventSet;
    NaiveFilterEventSet: typeof NaiveFilterEventSet;
    Eq: typeof Eq;
    Lt: typeof Lt;
    Var: typeof Var;
    Constant: typeof Constant;
    v: typeof v;
    c: typeof c;
    eq: typeof eq;
    ne: typeof ne;
    lt: typeof lt;
    gt: typeof gt;
    le: typeof le;
    ge: typeof ge;
    and: typeof and;
    or: typeof or;
    asc: typeof asc;
    desc: typeof desc;
    instr: typeof instr;
    reflectTables: typeof reflectTables;
  }
}

window.SqlEventSet = SqlEventSet;
window.EmptyEventSet = EmptyEventSet;
window.NaiveFilterEventSet = NaiveFilterEventSet;
window.Eq = Eq;
window.Var = Var;
window.Constant = Constant;
window.Lt = Lt;
window.v = v;
window.c = c;
window.eq = eq;
window.lt = lt;
window.gt = gt;
window.ge = ge;
window.le = le;
window.and = and;
window.or = or;
window.asc = asc;
window.desc = desc;
window.instr = instr;
window.reflectTables = reflectTables;

// window.Filter = Filter;
