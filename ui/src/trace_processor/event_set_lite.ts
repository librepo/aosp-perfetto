// Copyright (C) 2024 The Android Open Source Project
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

import {assertUnreachable} from '../base/logging';
import {getOrCreate} from '../base/utils';
import {ColumnType, SqlValue} from './query_result';

export namespace EventSet {
  export type EventSet = UnionEventSet | SrcEventSet;

  export interface UnionEventSet {
    readonly union: ReadonlyArray<EventSet>;
  }

  export type Schema = Record<string, ColumnType>;

  export interface SrcEventSet {
    readonly src: string;
    readonly schema: Schema;
    readonly filter?: EqFilter | InFilter;
  }

  export interface EqFilter {
    readonly col: string;
    readonly eq: SqlValue;
  }

  export interface InFilter {
    readonly col: string;
    readonly in: ReadonlyArray<SqlValue>;
  }

  export type Filter = EqFilter | InFilter;

  /**
   * Returns true if the event set implements a given schema.
   *
   * Note: `implements` is a reserved keyword in TS so we can't call this function
   * `implements`.
   *
   * @param eventSet - The event set to test.
   * @param testSchema - The schema to test against.
   */
  export function doesImplement(
    eventSet: EventSet,
    testSchema: Schema,
  ): boolean {
    const eventSetSchema = schema(eventSet);
    return Object.entries(testSchema).every(([name, kind]) => {
      return name in eventSetSchema && eventSetSchema[name] === kind;
    });
  }

  /**
   * Returns the most optimized version of a given event set.
   *
   * @param eventSet - The event set to optimize.
   */
  export function optimize(eventSet: EventSet): EventSet {
    if ('src' in eventSet) {
      // No optimization possible for individual event sets
      return eventSet;
    } else if ('union' in eventSet) {
      // Recursively optimize each event set of this union
      const optimizedUnion = eventSet.union.map(optimize);

      // Find all simple event sets and combine then based on src
      const combinedSrcSets = new Map<string, SrcEventSet[]>();
      const otherEventSets: EventSet[] = [];
      for (const e of optimizedUnion) {
        if ('src' in e) {
          const set = getOrCreate(combinedSrcSets, e.src, () => []);
          set.push(e);
        } else {
          otherEventSets.push(e);
        }
      }

      const mergedSrcSets = Array.from(combinedSrcSets.values()).map(
        (srcGroup) => {
          if (srcGroup.length === 1) return srcGroup[0];

          // Combine schema across all members in the union
          const combinedSchema = srcGroup.reduce((acc, e) => {
            Object.assign(acc, e.schema);
            return acc;
          }, {} as Schema);

          // Merge filters for the same src
          const inFilters: InFilter[] = [];
          for (const {filter} of srcGroup) {
            if (filter) {
              if ('eq' in filter) {
                inFilters.push({col: filter.col, in: [filter.eq]});
              } else {
                inFilters.push(filter);
              }
            }
          }

          const mergedFilter = mergeFilters(inFilters);
          return {
            src: srcGroup[0].src,
            schema: combinedSchema,
            filter: mergedFilter,
          };
        },
      );

      const finalUnion = [...mergedSrcSets, ...otherEventSets];

      if (finalUnion.length === 1) {
        return finalUnion[0];
      } else {
        return {union: finalUnion};
      }
    } else {
      assertUnreachable(eventSet);
    }
  }

  function mergeFilters(filters: InFilter[]): InFilter | undefined {
    if (filters.length === 0) return undefined;
    const col = filters[0].col;
    const values = new Set(filters.flatMap((filter) => filter.in));
    return {col, in: Array.from(values)};
  }

  /**
   * Get the schema of an event set.
   *
   * @param eventSet - The event set to get the schema of.
   */
  export function schema(eventSet: EventSet): Schema {
    if ('src' in eventSet) {
      return eventSet.schema;
    } else if ('union' in eventSet) {
      // Find the minimal set of columns that are supported by all event sets of
      // the union
      let sch: Record<string, ColumnType> | undefined = undefined;
      eventSet.union.forEach((e) => {
        const eSchema = schema(e);
        if (sch === undefined) {
          // First time just use this one
          sch = eSchema;
        } else {
          const newSch: Record<string, ColumnType> = {};
          for (const [key, kind] of Object.entries(sch)) {
            if (key in eSchema && eSchema[key] === kind) {
              newSch[key] = kind;
            }
          }
          sch = newSch;
        }
      });
      return sch ?? {};
    } else {
      assertUnreachable(eventSet);
    }
  }

  /**
   * Produce a query for this event set.
   *
   * @param eventSet - The event set to get the query for.
   * @param sch - The schema to use for extracting columns - if undefined, the
   * most specific possible schema is evaluated from the event set first and used
   * instead.
   */
  export function query(eventSet: EventSet, sch?: Schema): string {
    function filterToQuery(filter: Filter) {
      if ('eq' in filter) {
        return `where ${filter.col} = ${filter.eq}`;
      } else if ('in' in filter) {
        return `where ${filter.col} in (${filter.in.join(',')})`;
      } else {
        assertUnreachable(filter);
      }
    }

    sch = sch ?? schema(eventSet);
    if ('src' in eventSet) {
      const whereClause = eventSet.filter ? filterToQuery(eventSet.filter) : '';
      const cols = Object.keys(sch);
      return `select ${cols.join(', ')} from (${eventSet.src}) ${whereClause}`.trim();
    } else if ('union' in eventSet) {
      return eventSet.union
        .map((eventSet) => query(eventSet, sch))
        .join(' union all ');
    } else {
      assertUnreachable(eventSet);
    }
  }
}
