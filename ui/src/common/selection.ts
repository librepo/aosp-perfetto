// Copyright (C) 2022 The Android Open Source Project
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
import {NUM} from './query_result';

export type Event = {
  readonly id: string;
  readonly [key: string]: null|string|number;
}

interface Sort {
}

type Primative = null|string|boolean|number;

function union<T>(xs: Set<T>, ys: Set<T>): Set<T> {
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

interface Expr {
  buildQueryFragment(binding: Map<string, string>): string;
  execute(binding: Map<string, Primative>): Primative;
  freeVariables(): Set<string>;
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
    return `${a} ${op} ${b}`;
  }

  execute(binding: Map<string, Primative>): Primative {
    const a = this.left.execute(binding);
    const b = this.right.execute(binding);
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
    return "<=";
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! <= rhs!;
  }
}

class Lt extends BinOp implements Expr {
  sqlOp(): string {
    return "<";
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! < rhs!;
  }
}

class Ge extends BinOp implements Expr {
  sqlOp(): string {
    return ">=";
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! >= rhs!;
  }
}

class Gt extends BinOp implements Expr {
  sqlOp(): string {
    return ">";
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs! > rhs!;
  }
}

class Eq extends BinOp implements Expr {
  sqlOp(): string {
    return "=";
  }

  evaluate(lhs: Primative, rhs: Primative): Primative {
    return lhs === rhs;
  }
}

class Ne extends BinOp implements Expr {
  sqlOp(): string {
    return "!=";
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
    return binding.get(this.name)!;
  }

  execute(binding: Map<string, Primative>): Primative {
    return binding.get(this.name)!;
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
    } else if (typeof value === "string") {
      return value;
    } else if (typeof value === "boolean") {
      return value ? "TRUE" : "FALSE";
    } else {
      return String(value);
    }
  }

  execute(_: Map<string, Primative>): Primative {
    return this.value;
  }

  freeVariables(): Set<string> {
    return new Set<string>();
  }
}

type Filter = Expr;

export interface EntitySelection {
  // TODO(hjd): Not needed if we use isUnionSelection/isFooSelection everywhere.
  // Book keeping method to help us write optimise():
  kind(): string;

  // Methods for refining the set:
  // Note: these are all synchronous - we expect the cost (and hence any
  // queries) to be deferred to analysis time.
  filter(...filters: Filter[]): EntitySelection;
  sort(...sorts: Sort[]): EntitySelection;
  union(other: EntitySelection): EntitySelection;
  intersect(other: EntitySelection): EntitySelection;

  // Methods for analysing the set:
  // Note: these are all asynchronous - it's expected that these will
  // often have to do queries.
  count(): Promise<number>;
  isEmpty(): Promise<boolean>;
  materialise(): Promise<Event[]>;
}

interface UnionSelection extends EntitySelection {
  parents: EntitySelection[];
  readonly isUnion: true;
  create(...selections: EntitySelection[]): UnionSelection
}

interface IntersectionSelection extends EntitySelection {
  parents: EntitySelection[];
  readonly isIntersection: true;
  create(...selections: EntitySelection[]): IntersectionSelection;
}

// Optimisation
abstract class OptimisingSelection implements EntitySelection {
  filter(...filters: Filter[]): EntitySelection {
    const result = new NaiveFilterSelection(this, filters);
    const optimised = optimise(result);
    return optimised;
  }

  sort(...sorts: Sort[]): EntitySelection {
    const result = new NaiveSortSelection(this, sorts);
    const optimised = optimise(result);
    return optimised;
  }

  union(other: EntitySelection): EntitySelection {
    const result = new NaiveUnionSelection(this, other);
    const optimised = optimise(result);
    return optimised;
  }

  intersect(other: EntitySelection): EntitySelection {
    const result = new NaiveIntersectionSelection(this, other);
    const optimised = optimise(result);
    return optimised;
  }

  abstract kind(): string;
  abstract count(): Promise<number>;
  abstract isEmpty(): Promise<boolean>;
  abstract materialise(): Promise<Event[]>;
}

export class ConcreteSelection extends OptimisingSelection implements EntitySelection {
  readonly isConcreteSelection = true;
  readonly events: Event[];

  kind(): string {
    return "ConcreteSelection";
  }

  constructor(events: Event[]) {
    super();
    this.events = events;
  }

  count(): Promise<number> {
    return Promise.resolve(this.events.length);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(this.events.length === 0);
  }

  materialise(): Promise<Event[]> {
    return Promise.resolve(this.events.slice());
  }
}

export class SliceSelection extends OptimisingSelection implements EntitySelection {
  readonly engine: EngineProxy;
  readonly filters: Filter[];
  readonly sorts: Sort[];

  kind(): string {
    return "SliceSelection";
  }

  constructor(engine: EngineProxy, filters: Filter[], sorts: Sort[]) {
    super();
    this.engine = engine;
    this.filters = filters;
    this.sorts = sorts;
  }

  static all(engine: EngineProxy): SliceSelection {
    return new SliceSelection(engine, [], []);
  }

  private buildQueryFragment(): string {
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
      whereClause = " WHERE " + whereFragments.join(" AND ");
    }
    return `SELECT * FROM slice${whereClause}`;
  }

  async count(): Promise<number> {
    const fragment = this.buildQueryFragment();
    const query = `
      SELECT COUNT(1) as cnt FROM (${fragment});
    `;
    const result = await this.engine.query(query);
    const count = result.firstRow({cnt: NUM}).cnt;
    return count;
  }

  async isEmpty(): Promise<boolean> {
    const fragment = this.buildQueryFragment();
    const query = `
      SELECT 1 as hasAtLeastOneRow FROM (${fragment}) LIMIT 1;
    `;
    const result = await this.engine.query(query);
    return !result.iter({}).valid();
  }

  materialise(): Promise<Event[]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

// Implements filter of a parent set using TypeScript.
class NaiveFilterSelection extends OptimisingSelection implements EntitySelection {
  readonly parent: EntitySelection;
  readonly filters: Filter[];

  constructor(parent: EntitySelection, filters: Filter[]) {
    super();
    this.parent = parent;
    this.filters = filters;
  }

  kind(): string {
    return "NaiveFilterSelection";
  }

  count(): Promise<number> {
    return Promise.resolve(0);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(false);
  }

  async materialise(): Promise<Event[]> {
    const events = await this.parent.materialise();
    // TODO(hjd): apply filters here.
    return events;
  }
}

// Implements sort of a parent set using TypeScript.
class NaiveSortSelection extends OptimisingSelection implements EntitySelection {
  private readonly parent: EntitySelection;
  private readonly sorts: Sort[]

  constructor(parent: EntitySelection, sorts: Sort[]) {
    super();
    this.parent = parent;
    this.sorts = sorts;
  }

  kind(): string {
    return "NaiveSortSelection";
  }

  count(): Promise<number> {
    console.log(this.sorts);
    return this.parent.count();
  }

  isEmpty(): Promise<boolean> {
    return this.parent.isEmpty();
  }

  async materialise(): Promise<Event[]> {
    const events = await this.parent.materialise();
    // TODO(hjd): apply sort here.
    return events;
  }
}

// Implements union of N parents set using TypeScript.
export class NaiveUnionSelection extends OptimisingSelection implements UnionSelection {
  readonly isUnion = true;
  readonly parents: EntitySelection[];

  constructor(...selections: EntitySelection[]) {
    super();
    this.parents = selections;
  }

  create(...selections: EntitySelection[]): NaiveUnionSelection {
    return new NaiveUnionSelection(...selections);
  }

  kind(): string {
    return "NaiveUnionSelection";
  }

  count(): Promise<number> {
    // TODO(hjd): fix
    return Promise.resolve(0);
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

  async materialise(): Promise<Event[]> {
    const promises = this.parents.map(p => p.materialise());
    const groups = await Promise.all(promises);
    const seen = new Set<string>();
    const events = [];
    // TODO(hjd): Should do this in two fast passes.
    for (const group of groups) {
      for (const e of group) {
        if (!seen.has(e.id)) {
          events.push(e);
          seen.add(e.id);
        }
      }
    }
    return events;
  }
}

export class NaiveIntersectionSelection extends OptimisingSelection implements IntersectionSelection {
  readonly parents: EntitySelection[];
  readonly isIntersection = true;

  constructor(...selections: EntitySelection[]) {
    super();
    this.parents = selections;
  }

  create(...selections: EntitySelection[]): NaiveIntersectionSelection {
    return new NaiveIntersectionSelection(...selections);
  }

  kind(): string {
    return "NaiveIntersectionSelection";
  }

  count(): Promise<number> {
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
    // The intesection of zero sets maybe should be everything (and
    // hence non-empty) ...but that's a bit mathsy for us.
    return isEmpties.length > 0;
  }

  async materialise(): Promise<Event[]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}


export class EmptySelection extends OptimisingSelection implements EntitySelection {
  readonly isEmptySelection = true;

  constructor() {
    super();
  }

  static get(): EmptySelection {
    return emptySelection;
  }

  kind(): string {
    return "EmptySelection";
  }

  count(): Promise<number> {
    return Promise.resolve(0);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(true);
  }

  async materialise(): Promise<Event[]> {
    // TODO(hjd): Fix
    return Promise.resolve([]);
  }
}

export const emptySelection = new EmptySelection();


export function isEmptySelection(s: EntitySelection|EmptySelection): s is EmptySelection {
  return (s as EmptySelection).isEmptySelection;
}

export function isConcreteSelection(s: EntitySelection|EmptySelection): s is ConcreteSelection {
  return (s as ConcreteSelection).isConcreteSelection;
}

function isUnionSelection(s: EntitySelection|UnionSelection): s is UnionSelection {
  return (s as UnionSelection).isUnion && Array.isArray((s as UnionSelection).parents);
}

function isIntersectionSelection(s: EntitySelection|IntersectionSelection): s is IntersectionSelection {
  return (s as IntersectionSelection).isIntersection && Array.isArray((s as IntersectionSelection).parents);
}

function isArrayOf<P, Q>(predicate: (o: P|Q) => o is P, xs: (P|Q)[]): xs is P[] {
  return xs.every(predicate);
}

function shallowEquals<T>(a: T[], b: T[]): boolean {
  if (a.length !== b.length) {
    return false;
  }
  for (let i=0; i<a.length; ++i) {
    if (a[i] !== b[i]) {
      return false;
    }
  }
  return true;
}

// Exported for testing.
export function optimise(selection: EntitySelection): EntitySelection {
  // Empty selection can't be futher optimised.
  if (isEmptySelection(selection)) {
    return selection;
  }

  if (isConcreteSelection(selection)) {
    // A concrete selection with zero elements is the empty selection.
    if (selection.events.length === 0) {
      return EmptySelection.get();
    }
    // ...but otherwise can not be optimised further.
    return selection;
  }

  if (isUnionSelection(selection)) {
    let newParents = selection.parents.slice();

    // Empty sets don't contribute to the union.
    newParents = newParents.filter(p => p !== emptySelection);

    // union([]) is empty.
    if (newParents.length === 0) {
      return EmptySelection.get();
    }

    // union([a]) is a.
    if (newParents.length === 1) {
      return newParents[0];
    }

    // TODO(hjd): Union([a, a]) === a but maybe not worth optimising.

    // The union of concrete sets is a concrete set with all the events
    // in.
    if (isArrayOf(isConcreteSelection, newParents)) {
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
      return new ConcreteSelection(events);
    }

    if (shallowEquals(newParents, selection.parents)) {
      return selection;
    } else {
      return selection.create(...newParents);
    }
  }

  if (isIntersectionSelection(selection)) {
    // For any x: intersect([x, 0]) is 0
    for (const parent of selection.parents) {
      if (parent === emptySelection) {
        return emptySelection;
      }
    }
    return selection;
  }

  return selection;
}

function eq(left: Expr, right: Expr): Eq {
  return new Eq(left, right);
}
function ne(left: Expr, right: Expr): Ne {
  return new Ne(left, right);
}

function gt(left: Expr, right: Expr): Gt {
  return new Gt(left, right);
}

function ge(left: Expr, right: Expr): Ge {
  return new Ge(left, right);
}

function lt(left: Expr, right: Expr): Lt {
  return new Lt(left, right);
}

function le(left: Expr, right: Expr): Le {
  return new Le(left, right);
}

function c(value: Primative): Constant {
  return new Constant(value);
}

function v(name: string): Var {
  return new Var(name);
}

declare global {
  interface Window {
    SliceSelection: typeof SliceSelection;
    EmptySelection: typeof EmptySelection;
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
  }
}

window.SliceSelection = SliceSelection;
window.EmptySelection = EmptySelection;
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

//window.Filter = Filter;
