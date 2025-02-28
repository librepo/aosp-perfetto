// Copyright (C) 2025 The Android Open Source Project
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

import {assertExists} from '../../base/logging';
import {sqliteString} from '../../base/string_utils';
import {uuidv4} from '../../base/uuid';
import {runQuery} from '../../components/query_table/queries';
import {DatasetSliceTrack} from '../../components/tracks/dataset_slice_track';
import {
  createQueryCounterTrack,
  SqlTableCounterTrack,
} from '../../components/tracks/query_counter_track';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {Trace} from '../../public/trace';
import {TrackNode} from '../../public/workspace';
import {ColumnType} from '../../trace_processor/query_result';

/**
 * Aggregation types for the BreakdownTracks.
 * These aggregations will be displayed in a set of counter tracks.
 */
export enum BreakdownTrackAggType {
  COUNT = 'COUNT',
  MAX = 'MAX',
  SUM = 'SUM',
}

/**
 * Breakdown Tracks will always be shown first as
 * a counter track with the aggregation.
 *
 * Slice and pivot tracks will be slice tracks.
 */
enum BreakdownTrackType {
  AGGREGATION,
  SLICE,
  PIVOT,
}

interface BreakdownTrackSqlInfo {
  // Table columns of interest.
  // Tracks are always filtered/evaluated based on the ordering within
  // this array.
  columns: string[];
  tableName: string;
  valueCol?: string; // Value column needed for the counter tracks
  tsCol?: string; // Timestamp column name
  durCol?: string; // Duration column name
  joins?: BreakdownTrackJoins[]; // To be used for joining with other tables
}

interface BreakdownTrackJoins {
  joinTableName: string;
  joinColumns: string[];
}

export interface BreakdownTrackProps {
  trace: Trace;
  trackTitle: string; // Title for the top most track
  aggregationType: BreakdownTrackAggType;
  aggregation: BreakdownTrackSqlInfo; // Displayed as counter tracks
  modules?: string[]; // Perfetto modules needed to use tables
  slice?: BreakdownTrackSqlInfo; // Optional slice track displayed after counter tracks
  pivots?: BreakdownTrackSqlInfo; // Optional tracks based on specified columns
}

interface Filter {
  columnName: string;
  value?: string;
}

export class BreakdownTracks {
  private readonly props;
  private uri: string;
  private modulesClause: string;
  private sliceJoinClause?: string;
  private pivotJoinClause?: string;

  constructor(props: BreakdownTrackProps) {
    this.props = props;
    this.uri = `/breakdown_tracks_${this.props.aggregation.tableName}`;

    this.modulesClause = props.modules
      ? props.modules.map((m) => `INCLUDE PERFETTO MODULE ${m};`).join('\n')
      : '';

    if (this.props.slice?.joins !== undefined) {
      this.sliceJoinClause = this.getJoinClause(this.props.slice.joins);
    }

    if (this.props.pivots?.joins !== undefined) {
      this.pivotJoinClause = this.getJoinClause(this.props.pivots.joins);
    }
  }

  private getAggregationQuery(filtersClause: string) {
    if (this.props.aggregationType === BreakdownTrackAggType.COUNT) {
      return `
        intervals_overlap_count
        !((
            SELECT ${this.props.aggregation.tsCol} AS ts,
            ${this.props.aggregation.durCol} AS dur
            FROM ${this.props.aggregation.tableName}
            ${filtersClause}
        ), ts, dur)
      `;
    }

    return `
      SELECT
      ${this.props.aggregation.tsCol} AS ts,
      ${this.props.aggregation.durCol} dur,
      ${this.props.aggregationType}(${this.props.aggregation.valueCol}) AS value
      FROM _intervals
      ${filtersClause}
      GROUP BY ${this.props.aggregation.tsCol}
    `;
  }

  // TODO: Modify this to use self_interval_intersect when it is available.
  private getIntervals() {
    const {tsCol, durCol, valueCol, columns, tableName} =
      this.props.aggregation;

    return `
      CREATE OR REPLACE PERFETTO TABLE _intervals
      AS
      WITH
        x AS (
          SELECT overlap.*,
          lead(${tsCol}) OVER (PARTITION BY group_name ORDER BY ${tsCol}) - ${tsCol} AS dur
          FROM intervals_overlap_count_by_group!(${tableName}, ${tsCol}, ${durCol}, ${columns[columns.length - 1]}) overlap
        )
      SELECT x.ts, x.dur,
        ${columns.map((col) => `${tableName}.${col}`).join(', ')},
        ${tableName}.${valueCol}
      FROM x
      JOIN ${tableName}
        ON
          ${tableName}.${columns[columns.length - 1]} = x.group_name
          AND _is_spans_overlapping(x.ts, x.ts + x.dur, ${tableName}.${tsCol}, ${tableName}.${tsCol} + ${tableName}.${durCol});
    `;
  }

  private getJoinClause(joins: BreakdownTrackJoins[]) {
    return joins
      .map(
        ({joinTableName, joinColumns}) =>
          `JOIN ${joinTableName} USING(${joinColumns.join(', ')})`,
      )
      .join('\n');
  }

  async createTracks() {
    if (this.modulesClause !== '') {
      this.props.trace.engine.query(this.modulesClause);
    }

    if (this.props.aggregationType !== BreakdownTrackAggType.COUNT) {
      this.props.trace.engine.query(`
          INCLUDE PERFETTO MODULE intervals.overlap;

          CREATE OR REPLACE PERFETTO FUNCTION _is_spans_overlapping(
            ts1 LONG,
            ts_end1 LONG,
            ts2 LONG,
            ts_end2 LONG)
          RETURNS BOOL
          AS
          SELECT (IIF($ts1 < $ts2, $ts2, $ts1) < IIF($ts_end1 < $ts_end2, $ts_end1, $ts_end2));

          ${this.getIntervals()}
        `);
    }

    const rootTrackNode = await this.createCounterTrackNode(
      `${this.props.trackTitle}`,
      [],
    );

    this.createBreakdownHierarchy(
      [],
      rootTrackNode,
      this.props.aggregation,
      0,
      BreakdownTrackType.AGGREGATION,
    );

    return rootTrackNode;
  }

  private async createBreakdownHierarchy(
    filters: Filter[],
    parent: TrackNode,
    sqlInfo: BreakdownTrackSqlInfo,
    colIndex: number,
    trackType: BreakdownTrackType,
  ) {
    const {columns} = sqlInfo;
    if (colIndex === columns.length) {
      return;
    }

    const currColName = columns[colIndex];
    let joinClause = '';

    if (this.sliceJoinClause && trackType === BreakdownTrackType.SLICE) {
      joinClause = this.sliceJoinClause;
    }

    if (this.pivotJoinClause && trackType === BreakdownTrackType.PIVOT) {
      joinClause = this.pivotJoinClause;
    }

    const query = `
    ${this.modulesClause}

    SELECT DISTINCT ${currColName}
    FROM ${this.props.aggregation.tableName}
    ${joinClause}
    ${filters.length > 0 ? `WHERE ${buildFilterSqlClause(filters)}` : ''}`;

    const res = await runQuery(query, this.props.trace.engine);

    if (res.error) {
      throw Error(`Track hierarchy query error: ${res.error}`);
    }

    res.rows.forEach(async (r) => {
      const newFilters = [
        ...filters,
        {
          columnName: currColName,
          value: r[currColName]?.toString(),
        },
      ];

      const title = `${r[currColName]?.toString()}`;

      let currNode;
      let nextTrackType = trackType;
      let nextColIndex = colIndex + 1;
      let nextSqlInfo = sqlInfo;

      switch (trackType) {
        case BreakdownTrackType.AGGREGATION:
          currNode = await this.createCounterTrackNode(title, newFilters);
          if (this.props.slice && colIndex === columns.length - 1) {
            nextTrackType = BreakdownTrackType.SLICE;
            nextColIndex = 0;
            nextSqlInfo = this.props.slice;
          }
          break;
        case BreakdownTrackType.SLICE:
          currNode = await this.createSliceTrackNode(
            title,
            newFilters,
            colIndex,
            sqlInfo,
            trackType,
          );
          if (this.props.pivots && colIndex === columns.length - 1) {
            nextTrackType = BreakdownTrackType.PIVOT;
            nextColIndex = 0;
            nextSqlInfo = this.props.pivots;
          }
          break;
        default:
          currNode = await this.createSliceTrackNode(
            title,
            newFilters,
            colIndex,
            sqlInfo,
            trackType,
          );
      }

      parent.addChildInOrder(currNode);
      this.createBreakdownHierarchy(
        newFilters,
        currNode,
        nextSqlInfo,
        nextColIndex,
        nextTrackType,
      );
    });
  }

  private async createSliceTrackNode(
    title: string,
    newFilters: Filter[],
    i: number,
    sqlInfo: BreakdownTrackSqlInfo,
    trackType: BreakdownTrackType,
  ) {
    let joinClause = '';

    if (this.sliceJoinClause && trackType === BreakdownTrackType.SLICE) {
      joinClause = this.sliceJoinClause;
    } else if (this.pivotJoinClause && trackType === BreakdownTrackType.PIVOT) {
      joinClause = this.pivotJoinClause;
    }

    return await this.createTrackNode(
      `${title}_${uuidv4()}`,
      newFilters,
      (uri: string, filtersClause: string) => {
        return createQuerySliceTrack({
          trace: this.props.trace,
          uri,
          data: {
            sqlSource: `
            SELECT ${sqlInfo.tsCol} AS ts,
              ${sqlInfo.durCol} AS dur,
              ${sqlInfo.columns[i]} AS name
            FROM ${this.props.aggregation.tableName}
            ${joinClause}
            ${filtersClause}
          `,
            columns: ['ts', 'dur', 'name'],
          },
        });
      },
    );
  }

  private async getCounterTrackSortOrder(filtersClause: string) {
    const counts = await runQuery(
      `
                SELECT MAX(value) as max_value FROM
                (
                  ${this.getAggregationQuery(filtersClause)}
                )
              `,
      this.props.trace.engine,
    );

    return Number.parseInt(
      assertExists(counts.rows[0]['max_value']).toString(),
    );
  }

  private async createCounterTrackNode(title: string, newFilters: Filter[]) {
    return await this.createTrackNode(
      title,
      newFilters,
      (uri: string, filtersClause: string) => {
        return createQueryCounterTrack({
          trace: this.props.trace,
          uri,
          data: {
            sqlSource: `
              SELECT ts, value FROM
              (${this.getAggregationQuery(filtersClause)})
            `,
          },
          columns: {
            ts: 'ts',
            value: 'value',
          },
        });
      },
      (filterClause) => this.getCounterTrackSortOrder(filterClause),
    );
  }

  private async createTrackNode(
    title: string,
    filters: Filter[],
    createTrack: (
      uri: string,
      filtersClause: string,
    ) => Promise<
      | SqlTableCounterTrack
      | DatasetSliceTrack<{
          id: number;
          ts: bigint;
          dur: bigint;
          name: string;
        }>
    >,
    getSortOrder?: (filterClause: string) => Promise<number>,
  ) {
    const filtersClause =
      filters.length > 0 ? `\nWHERE ${buildFilterSqlClause(filters)}` : '';
    const uri = `${this.uri}_${uuidv4()}`;

    const track = await createTrack(uri, filtersClause);

    this.props.trace.tracks.registerTrack({
      uri,
      title,
      track,
    });

    const sortOrder = await getSortOrder?.(filtersClause);

    return new TrackNode({
      title,
      uri,
      sortOrder: sortOrder !== undefined ? -sortOrder : undefined,
    });
  }
}

function buildFilterSqlClause(filters: Filter[]) {
  return filters.map((filter) => `${filterToSql(filter)}`).join(' AND ');
}

function filterToSql(filter: Filter) {
  const {columnName, value} = filter;

  let filterValue: ColumnType | undefined;
  if (value !== undefined) {
    if (Number.isNaN(Number.parseFloat(value))) {
      filterValue = sqliteString(value);
    } else if (!Number.isInteger(Number.parseFloat(value))) {
      filterValue = Number(value);
    } else {
      filterValue = BigInt(value);
    }
  }

  return `${columnName} = ${filterValue === undefined ? '' : filterValue}`;
}
