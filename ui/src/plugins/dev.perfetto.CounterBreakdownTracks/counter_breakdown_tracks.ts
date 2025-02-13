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

import {runQuery} from '../../components/query_table/queries';
import {createQueryCounterTrack} from '../../components/tracks/query_counter_track';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {Trace} from '../../public/trace';
import {Track} from '../../public/track';
import {TrackNode} from '../../public/workspace';
import {
  filterToSql,
  VisFilter,
  VisFilterOptions,
} from '../dev.perfetto.ExplorePage/data_visualiser/filters';

export enum CounterBreakdownTrackAggType {
  COUNT = 'count',
}

export interface CounterBreakdownTrackAgg {
  type: CounterBreakdownTrackAggType;
  tsCol: string;
  durCol: string;
  tableName: string;
}

export interface CounterBreakdownTrackProps {
  trace: Trace;
  columns: string[];
  tableName: string;
  modules: string[];
  aggregation: CounterBreakdownTrackAgg;
  sliceName: string;
  joinCol: string;
}

export class CounterBreakdownTracks {
  private readonly breakdownTrackProps;
  private uri: string;

  constructor(props: CounterBreakdownTrackProps) {
    this.breakdownTrackProps = props;
    this.uri = `${this.breakdownTrackProps.tableName}`;
  }

  async createTracks() {
    this.breakdownTrackProps.trace.engine.query(`
      ${this.breakdownTrackProps.modules
        .map((m) => `INCLUDE PERFETTO MODULE ${m};`)
        .join('\n')}`);

    const rootTrackNode = await this.createCounterTrackNode(
      `${this.breakdownTrackProps.tableName} Counter Breakdown`,
      [],
    );

    this.createBreakdownHierarchy(0, [], rootTrackNode);

    return rootTrackNode;
  }

  private async createBreakdownHierarchy(
    currIndex: number,
    filters: VisFilter[],
    parent: TrackNode,
  ) {
    if (currIndex === this.breakdownTrackProps.columns.length) {
      return;
    }

    const currColName = this.breakdownTrackProps.columns[currIndex];

    const query = `
    ${this.breakdownTrackProps.modules
      .map((m) => `INCLUDE PERFETTO MODULE ${m};`)
      .join('\n')}

    SELECT DISTINCT ${currColName}
    FROM ${this.breakdownTrackProps.aggregation.tableName}
    ${filters.length > 0 ? `WHERE ${filters.map((f) => filterToSql(f)).join(' AND ')}` : ''}`;

    const res = await runQuery(query, this.breakdownTrackProps.trace.engine);

    if (res.error) {
      throw Error(`Track hierarchy query error: ${res.error}`);
    }

    res.rows.forEach(async (r) => {
      const newFilters = [
        ...filters,
        {
          filterOption: VisFilterOptions['equals to'],
          columnName: currColName,
          value: r[currColName]?.toString(),
        },
      ];

      let currNode;
      const title = `${currColName}: ${r[currColName]?.toString()}`;
      if (currIndex < this.breakdownTrackProps.columns.length - 1) {
        currNode = await this.createCounterTrackNode(title, newFilters);
      } else {
        currNode = await this.createSliceTrackNode(title, newFilters);
      }

      parent.addChildLast(currNode);

      this.createBreakdownHierarchy(currIndex + 1, newFilters, currNode);
    });
  }

  private async createSliceTrackNode(title: string, newFilters: VisFilter[]) {
    return await this.createTrackNode(
      title,
      newFilters,
      (uri: string, filtersClause: string) => {
        return createQuerySliceTrack({
          trace: this.breakdownTrackProps.trace,
          uri,
          data: {
            sqlSource: `
            SELECT ts, dur, ${this.breakdownTrackProps.sliceName}
            FROM ${this.breakdownTrackProps.tableName}
            JOIN ${this.breakdownTrackProps.aggregation.tableName} USING(${this.breakdownTrackProps.joinCol})
            ${filtersClause}
          `,
            columns: ['ts', 'dur', 'name'],
          },
        });
      },
    );
  }

  private async createCounterTrackNode(title: string, newFilters: VisFilter[]) {
    return await this.createTrackNode(
      title,
      newFilters,
      (uri: string, filtersClause: string) => {
        return createQueryCounterTrack({
          trace: this.breakdownTrackProps.trace,
          uri,
          data: {
            sqlSource: `
                SELECT ts, value FROM
                intervals_overlap_count
                !((
                  SELECT ${this.breakdownTrackProps.aggregation.tsCol} AS ts,
                  ${this.breakdownTrackProps.aggregation.durCol} AS dur
                  FROM ${this.breakdownTrackProps.aggregation.tableName}
                  ${filtersClause}
                ), ts, dur)
              `,
          },
          columns: {
            ts: 'ts',
            value: 'value',
          },
        });
      },
    );
  }

  private async createTrackNode(
    title: string,
    filters: VisFilter[],
    createTrack: (uri: string, filtersClause: string) => Promise<Track>,
  ) {
    const filtersClause =
      filters.length > 0
        ? `WHERE ${filters.map((f) => filterToSql(f)).join(' AND ')}`
        : '';
    const uri = this.uri + '_' + title + filtersClause;

    const track = await createTrack(uri, filtersClause);

    this.breakdownTrackProps.trace.tracks.registerTrack({
      uri,
      title,
      track,
    });

    return new TrackNode({
      title,
      uri,
    });
  }
}
