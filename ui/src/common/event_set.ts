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

// A single value. These are often retived from trace_processor so
// need to map to the related sqlite type:
// null = NULL, string = TEXT, number = INTEGER/REAL, boolean = INTEGER
export type Primitive = null|string|boolean|number;

// A single trace Event.
// Events have:
// - A globally unique identifier `id`.
// - Zero or more key/value pairs.
// Note: Events do *not* have all possible keys/value pairs for the
// given id. It is expected that users will only materialise the
// key/value pairs relevant to the specific use case at hand.
export type UntypedEvent = {
  readonly id: string,
  readonly [key: string]: Primitive,
};

export type Event<T> = {
  [Property in keyof T]: T[Property];
};

export const NullType = null;
export const NumType = 0;
export const StrType = 'str';
export const IdType = 'id';

type KeyType = typeof NumType | typeof StrType | typeof NullType | typeof IdType;

type KeySet = {
  readonly id: typeof IdType,
  readonly [key: string]: KeyType,
};

// An EventSet is a:
// - ordered
// - immutable
// - subset
// of events in the trace.
export interface UntypedEventSet {
  // All possible keys for Events in this EventSet.
  readonly keys: KeySet;

  // Methods for refining the set.
  // Note: these are all synchronous - we expect the cost (and hence
  // any asynchronous queries) to be deferred to analysis time.
  filter(...filters: Filter[]): UntypedEventSet;
  sort(...sorts: Sort[]): UntypedEventSet;
  union(other: UntypedEventSet): UntypedEventSet;
  intersect(other: UntypedEventSet): UntypedEventSet;

  // Methods for analysing the set.
  // Note: these are all asynchronous - it's expected that these will
  // often have to do queries.
  count(): Promise<number>;
  isEmpty(): Promise<boolean>;
  materialise(keys: KeySet, offset?: number, limit?: number):
      Promise<UntypedConcreteEventSet>;
}

type KeyUnion<P, Q> = P & Q;

export interface EventSet<P extends KeySet> extends UntypedEventSet {
  // All possible keys for Events in this EventSet.
  readonly keys: KeySet;

  // Methods for refining the set.
  // Note: these are all synchronous - we expect the cost (and hence
  // any asynchronous queries) to be deferred to analysis time.
  filter(...filters: Filter[]): EventSet<P>;
  sort(...sorts: Sort[]): EventSet<P>;
  union<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>>;
  intersect<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>>;

  // Methods for analysing the set.
  // Note: these are all asynchronous - it's expected that these will
  // often have to do queries.
  count(): Promise<number>;
  isEmpty(): Promise<boolean>;
  materialise<T extends P>(keys: T, offset?: number, limit?: number):
      Promise<ConcreteEventSet<T>>;
}

// An expression that operates on an Event and produces a Primitive as
// output. Expressions have to work both in JavaScript and in SQL.
// In SQL users can use buildQueryFragment to convert the expression
// into a snippet of SQL. For JavaScript they call execute(). In both
// cases you need to know which keys the expression uses, for this call
// `freeVariables`.
export interface Expr {
  // Return a fragment of SQL that can be used to evaluate the
  // expression. `binding` maps key names to column names in the
  // resulting SQL. The caller must ensure that binding includes at
  // least all the keys from `freeVariables`.
  buildQueryFragment(binding: Map<string, string>): string;

  // Run the expression on an Event. The caller must ensure that event
  // has all the keys from `freeVariables` materialised.
  execute(event: UntypedEvent): Primitive;

  // Returns the set of keys used in this expression.
  // For example in an expression representing `(foo + 4) * bar`
  // freeVariables would return the set {'foo', 'bar'}.
  freeVariables(): Set<string>;
}

// A filter is a (normally boolean) expression.
export type Filter = Expr;

// Sorting direction.
export enum Direction {
  Ascending = 1,
  Descending = 2,
}

// A sort is an expression combined with a direction:
export interface Sort {
  direction: Direction;
  expression: Expr;
}

// An EventSet where the Event are accesible synchronously.
interface UntypedConcreteEventSet extends UntypedEventSet {
  readonly events: UntypedEvent[];
}

interface ConcreteEventSet<T extends KeySet> extends EventSet<T> {
  readonly events: Event<T>[];
}
