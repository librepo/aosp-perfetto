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

// XXX
//import {isSetEqual} from '../base/set_utils';

// A single value. These are often retived from trace_processor so
// need to map to the related sqlite type:
// null = NULL, string = TEXT, number = INTEGER/REAL, boolean = INTEGER
export type Primitive = null|string|boolean|number;

export const Null = 'null' as const;
export const Num = 'num' as const;
export const Str = 'str' as const;
export const Id = 'id' as const;
export const Bool = 'bool' as const;

// values may be of any of the above types:
type KeyType = typeof Num|typeof Str|typeof Null|typeof Id|typeof Bool;

// KeySet is a specification for the key/value pairs on an Event.
// - Every event must have a string ID.
// - In addition Events may have 1 or more key/value pairs.
// The *specification* for the key/value pair has to be *precisely* one
// of the KeySet constants above. So:
// const thisTypeChecks: KeySet = { id: Id, foo: Str };
// const thisDoesNot: KeySet = { id: Id, foo: "bar" };
// Since although are is a string it's not a KeySet.
export type KeySet = {
//  readonly id: typeof Id,
  readonly [key: string]: KeyType,
};

export interface EmptyKeySet extends KeySet {
//  readonly id: typeof Id;
}

// A particular key/value pair on an Event matches the relevant entry
// on the KeySet if the KeyType and the value type 'match':
// Id => string
// Str => string
// Bool => boolean
// Null => null
// Num => number
type KeyToType = {
  'num': number,
  'str': string,
  'bool': boolean,
  'null': null,
  'id': string,
};

type ConformingValue<T> = T extends keyof KeyToType ? KeyToType[T] : void;

// A single trace Event.
// Events have:
// - A globally unique identifier `id`.
// - Zero or more key/value pairs.
// Note: Events do *not* have to have all possible keys/value pairs for
// the given id. It is expected that users will only materialise the
// key/value pairs relevant to the specific use case at hand.
export type UntypedEvent = {
  readonly id: string,
  readonly [key: string]: Primitive,
};

export type Event<K extends KeySet> = {
  [Property in keyof K]: ConformingValue<K[Property]>;
};

//type KeyUnionSingle<K extends keyof P | keyof Q, P extends KeySet, Q extends KeySet>
//  = K extends keyof P & keyof Q ? P[K] : (
//    K extends keyof P ? P[K] : (
//      K extends keyof Q ? Q[K] : never
//    )
//  );
//
//type KeyUnion<P extends KeySet, Q extends KeySet> = {
//  [K in keyof P|keyof Q]: KeyUnionSingle<K, P, Q>;
//};

//type KeyUnion<P, Q> = P&Q;

// An EventSet is a:
// - ordered
// - immutable
// - subset
// of events in the trace.
export interface EventSet<P extends KeySet> {
  // All possible keys for Events in this EventSet.
  readonly keys: P;

  // Methods for refining the set.
  // Note: these are all synchronous - we expect the cost (and hence
  // any asynchronous queries) to be deferred to analysis time.
  //filter(...filters: Filter[]): EventSet<P>;
  //sort(...sorts: Sort[]): EventSet<P>;
  //union<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>>;
  //intersect<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>>;

  // Methods for analysing the set.
  // Note: these are all asynchronous - it's expected that these will
  // often have to do queries.
  count(): Promise<number>;
  isEmpty(): Promise<boolean>;
  //materialise<T extends P>(keys: T, offset?: number, limit?: number): Promise<ConcreteEventSet<T>>;
}

export interface UnionEventSet<T extends KeySet> extends EventSet<T> {
  readonly parents: EventSet<KeySet>[];
  readonly isUnion: true;
  create(...selections: EventSet<KeySet>[]): UnionEventSet<T>
}

export interface IntersectionEventSet<T extends KeySet> extends EventSet<T> {
  readonly parents: EventSet<KeySet>[];
  readonly isIntersection: true;
  create(...selections: EventSet<KeySet>[]): IntersectionEventSet<T>;
}

export interface FilterEventSet<T extends KeySet> extends EventSet<T> {
  readonly parent: EventSet<T>;
  readonly filters: Filter[];
  readonly isFilter: true;
}

export interface SortEventSet<T extends KeySet> extends EventSet<T> {
  readonly parent: EventSet<T>;
  readonly sorts: Sort[];
  readonly isSort: true;
}

export type UntypedEventSet = EventSet<KeySet>;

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
  ASC,
  DESC,
}

// A sort is an expression combined with a direction:
export interface Sort {
  direction: Direction;
  expression: Expr;
}

// XXX: comment
export abstract class OptimisingEventSet<P extends KeySet> implements EventSet<P> {
  abstract readonly keys: P;

  //filter(...filters: Filter[]): EventSet<P> {
  //  const result = new NaiveFilterEventSet(this, filters);
  //  const optimised = optimise(result);
  //  return optimised;
  //}

  //sort(...sorts: Sort[]): EventSet<P> {
  //  const result = new NaiveSortEventSet(this, sorts);
  //  const optimised = optimise(result);
  //  return optimised;
  //}

  //union<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>> {
  //  const result = new NaiveUnionEventSet(this, other);
  //  const optimised = optimise(result);
  //  return optimised;
  //}

  //intersect<Q extends KeySet>(other: EventSet<Q>): EventSet<KeyUnion<P, Q>> {
  //  const result = new NaiveIntersectionEventSet(this, other);
  //  const optimised = optimise(result);
  //  return optimised;
  //}

  abstract count(): Promise<number>;
  abstract isEmpty(): Promise<boolean>;
  abstract materialise<Q extends P>(keys: Q, offset?: number, limit?: number): Promise<ConcreteEventSet<Q>>;
}

//export class NaiveIntersectionEventSet<T extends KeySet> extends OptimisingEventSet<T> implements IntersectionEventSet<T> {
//
//
//}

export class EmptyEventSet<T extends KeySet> extends OptimisingEventSet<T> implements EventSet<T> {
  readonly isEmptyEventSet = true;
  readonly keys: T;

  constructor(keys: T) {
    super();
    this.keys = keys;
  }

  static get(): EmptyEventSet<EmptyKeySet> {
    return new EmptyEventSet<EmptyKeySet>({});
  }

  count(): Promise<number> {
    return Promise.resolve(0);
  }

  isEmpty(): Promise<boolean> {
    return Promise.resolve(true);
  }

  async materialise<Q extends T>(keys: Q, _offset?: number, _limit?: number): Promise<ConcreteEventSet<Q>> {
    return Promise.resolve(new ConcreteEventSet<Q>(keys, []));
  }
}


export class ConcreteEventSet<P extends KeySet> extends OptimisingEventSet<P> implements EventSet<P> {
  readonly isConcreteEventSet = true;
  readonly events: Event<P>[];
  readonly keys: P;

  //static create<P extends KeySet>(events: Event<P>[]): ConcreteEventSet<P> {
  //  const keys: P = {};
  //  //for (const e of events) {
  //  //  for (const k of Object.keys(e)) {
  //  //    keys.add(k);
  //  //  }
  //  //}
  //  return new ConcreteEventSet<P>(keys, events);
  //}

  //static from<Q extends P>(keys: undefined|Q, events: Event<P>[]): ConcreteEventSet<Q> {
  //  const actualKeys = new Set(keys === undefined ? [] : keys);
  //  actualKeys.add('id');
  //  return new ConcreteEventSet<Q>(actualKeys, events);
  //}

  constructor(keys: P, events: Event<P>[]) {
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

  materialise<Q extends P>(keys: Q, offset?: number, limit?: number): Promise<ConcreteEventSet<Q>> {
    const actualOffset = offset === undefined ? 0 : offset;
    const actualEnd = limit === undefined ? this.events.length : actualOffset + limit;

    const shouldFilter = !shallowEquals(keys, this.keys);
    const shouldSlice = actualOffset !== 0 || actualEnd !== this.events.length;

    if (!shouldFilter && !shouldSlice) {
      return Promise.resolve(this as any as ConcreteEventSet<Q>);
    }

    let events = this.events as any as Event<Q>[];

    if (shouldFilter) {
      events = this.events.map((e) => {
        const result: any = {};
        for (const k in keys) {
          result[k] = e[k];
        }
        return result as Event<Q>;
      });
    }

    if (shouldSlice) {
      events = events.slice(actualOffset, actualEnd);
    }

    return Promise.resolve(new ConcreteEventSet<Q>(keys, events));
  }
}

//export function isFilterEventSet(s: EventSet|FilterEventSet): s is FilterEventSet {
//  return (s as FilterEventSet).isFilter && Array.isArray((s as FilterEventSet).filters);
//}
//
//export function isSortEventSet(s: EventSet|FilterEventSet): s is SortEventSet {
//  return (s as SortEventSet).isSort && Array.isArray((s as SortEventSet).sorts);
//}
//

export function isEmptyEventSet<T extends KeySet>(s: EventSet<T>|EmptyEventSet<T>): s is EmptyEventSet<T> {
  return !!((s as EmptyEventSet<T>).isEmptyEventSet);
}


export function isConcreteEventSet<T extends KeySet>(s: EventSet<T>|ConcreteEventSet<T>): s is ConcreteEventSet<T> {
  return !!((s as ConcreteEventSet<T>).isConcreteEventSet);
}

//function isUnionEventSet(s: EventSet|UnionEventSet): s is UnionEventSet {
//  return (s as UnionEventSet).isUnion && Array.isArray((s as UnionEventSet).parents);
//}
//
//function isIntersectionEventSet(s: EventSet|IntersectionEventSet): s is IntersectionEventSet {
//  return (s as IntersectionEventSet).isIntersection && Array.isArray((s as IntersectionEventSet).parents);
//}

export function optimise<T extends KeySet>(events: EventSet<T>): EventSet<T> {
  return events;
}

// XXX: move out
function shallowEquals(a: KeySet, b: KeySet): boolean {
  for (const k in a) {
    if (a[k] !== b[k]) {
      return false;
    }
  }
  for (const k in b) {
    if (b[k] !== a[k]) {
      return false;
    }
  }
  return true;
}


type Definition = {
  nums: number[];
};

type ErrorBrand<T extends string> = { [k in T]: void };

const empty = () => {
  const d: Definition = {
    nums: [],
  };
  return {
    addNumber: addNumber<never>(d),
  };
};

type AddNumberBuilder<Nums extends number> = {
    // When the user calls addNumber(x: T), check that T doesn't
    // already exist in Nums. If it doesnt, continue the builder
    // and add T to the Nums set.
    addNumber: <T extends number>(
      x: T extends Nums ? ErrorBrand<'Number already declared'> : T
    ) => AddNumberBuilder<Nums | T>,

    // Finalize the builder, returning a function that asserts that x
    // exists in our Nums set.
    done: () => <T extends number>(
      x: T extends Nums ? T : ErrorBrand<'Not a legal number'>
    ) => void
}

// To implement the partial evaluation builder, the addNumber function
// returns a function that returns an AddNumberBuilder.
const addNumber = <Nums extends number>(d: Definition) => {
  return <T extends number>(x: T extends Nums ? ErrorBrand<'Number already declared'> : T): AddNumberBuilder<Nums | T> => {
      d.nums.push(x as unknown as number);
      return {
          addNumber: addNumber<Nums | T>(d),
          done: done()
      };
  }
}

// The done function returns a function that returns our validation
// function.
const done = <Nums extends number>() => {
    return () => {
        return <T extends number>(
            _: T extends Nums ? T : ErrorBrand<'Not a legal number'>
        ) => {
        }
    };
}

const myBuilder = empty()
    .addNumber(7)
    .addNumber(5)
    .done();
console.log(myBuilder)
