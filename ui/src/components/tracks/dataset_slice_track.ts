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

import m from 'mithril';
import {generateSqlWithInternalLayout} from '../sql_utils/layout';
import {createView} from '../../trace_processor/sql_utils';
import {Slice} from '../../public/track';
import {sqlNameSafe} from '../../base/string_utils';
import {Trace} from '../../public/trace';
import {
  Dataset,
  DatasetSchema,
  filterToQuery,
  SourceDataset,
} from '../../trace_processor/dataset';
import {LONG, NUM} from '../../trace_processor/query_result';
import {assertIsInstance, assertTrue} from '../../base/logging';
import {ColorScheme} from '../../base/color_scheme';
import {TrackEventDetails, TrackEventSelection} from '../../public/selection';
import {TrackEventDetailsPanel} from '../../public/details_panel';
import {Time} from '../../base/time';
import {SLICE_LAYOUT_FIT_CONTENT_DEFAULTS} from './slice_layout';
import {
  BASE_ROW,
  BaseRow,
  BaseSliceTrack,
  OnSliceOverArgs,
  SLICE_FLAGS_INCOMPLETE,
  SLICE_FLAGS_INSTANT,
} from './base_slice_track';
import {ThreadSliceDetailsPanel} from '../details/thread_slice_details_tab';
import {TraceImpl} from '../../core/trace_impl';
import {getColorForSlice} from '../colorizer';
import {formatDuration} from '../time_utils';

/**
 * This track implementation is defined using a dataset, with optional automatic
 * layout functionality.
 *
 * At the bare minimum, the following columns must be available in the dataset:
 *
 * - id: NUM
 * - ts: LONG
 * - dur: LONG
 * - name: STR
 *
 * If a `depth: NUM` column is provided, this shall be used to show the depth of
 * the slice, otherwise the slices shall be arranged automatically to avoid
 * overlapping slices.
 */

export interface DatasetSliceTrackAttrs<T extends DatasetSchema> {
  readonly trace: Trace;
  readonly uri: string;

  // This dataset provides the source of the slices to be displayed on this
  // track. One might expect to pass a list of slice-like javascript objects
  // into a track.
  readonly dataset: SourceDataset<T>;

  // Optional: An initial estimate for the maximum `depth` value, which defines
  // the height of the track. Providing this upfront can improve stability and
  // minimize flickering while scrolling through the timeline. The track height
  // will still adjust dynamically as slices are loaded.
  readonly initialMaxDepth?: number;

  // Optional: Defines the root table from which this track retrieves its data.
  // This serves as the root `id` namespace for the track, typically a
  // well-known table name.
  //
  // For example, many tables are merely contain a subset of the rows in the
  // `slice` table but with a few extra columns. However, the `id`s are
  // unchanged.
  //
  // This field is used primarily by the SQL selection resolving subsystem
  // (deeplinks et al) so folks coming from outside perfetto can locate slices
  // on tracks using this root table name.
  //
  // TODO(stevegolton): Consider moving this to `Dataset`.
  readonly rootTableName?: string;

  // Optional: Define a function which can override the color scheme for each
  // slice in the dataset. If omitted, the default slice colour scheme will be
  // used instead.
  colorizer?(row: T): ColorScheme;

  // Optional: Mapping from row to title.
  title?(row: T): string;

  // Optional: Return a tooltip.
  tooltip?(row: T): string[];

  // Optional: A callback used to customize the details panel displayed when an
  // event on this track is selected. The callback function is called every time
  // an event on this track is selected.
  detailsPanel?(row: T): TrackEventDetailsPanel;

  // Optional: A callback used to define the fill ratio for each slice on the
  // track based on the row. The fill ratio is an optional bit of information
  // that can be rendered on each slice. This feature shows a little horizontal
  // bar on each slice which can indicate all sorts of values.
  fillRatio?(row: T): number;

  // Optional: Define a set of buttons to show on in the track shell.
  shellButtons?(): m.Children;
}

// This is the minimum viable schema that all datasets must implement.
const rowSchema = {
  id: NUM,
  ts: LONG,
  dur: LONG,
};

type ROW_SCHEMA = typeof rowSchema;

export class DatasetSliceTrack<T extends ROW_SCHEMA> extends BaseSliceTrack<
  Slice,
  BaseRow & T
> {
  protected readonly sqlSource: string;
  private readonly createTableOnInit: boolean;
  readonly rootTableName?: string;

  constructor(private readonly attrs: DatasetSliceTrackAttrs<T>) {
    super(attrs.trace, attrs.uri, {...BASE_ROW, ...attrs.dataset.schema});

    // This is the minimum viable implementation that the source dataset must
    // implement for the track to work properly. Typescript should enforce this
    // now, but typescript can be worked around, and checking it is cheap.
    // Better to error out early.
    assertTrue(this.attrs.dataset.implements(rowSchema));

    // If the dataset already has a depth property, don't bother doing the
    // automatic layout.
    if (attrs.dataset.implements({depth: NUM})) {
      // The dataset already has a depth property, we don't need to handle the
      // layout ourselves.
      this.sqlSource = attrs.dataset.query();
      this.createTableOnInit = false;
    } else {
      // The dataset doesn't have a depth column, create a new table (on init)
      // that lays out slices automatically.
      this.createTableOnInit = true;
      this.sqlSource = `__dataset_slice_track_${sqlNameSafe(attrs.uri)}`;
    }

    this.rootTableName = attrs.rootTableName;

    this.sliceLayout = {
      ...SLICE_LAYOUT_FIT_CONTENT_DEFAULTS,
      depthGuess: attrs.initialMaxDepth,
    };
  }

  rowToSlice(row: BaseRow & T): Slice {
    const slice = this.rowToSliceBase(row);

    // If we have a name, use it, otherwise just don't name the slices
    const title =
      this.attrs.title?.(row) ??
      ('name' in row && typeof row.name === 'string' ? row.name : '');

    return {
      ...slice,
      title: this.attrs.title?.(row) ?? title,
      colorScheme: this.attrs.colorizer?.(row) ?? getColorForSlice(title),
      fillRatio: this.attrs.fillRatio?.(row) ?? slice.fillRatio,
    };
  }

  async onInit() {
    if (!this.createTableOnInit) return undefined;

    const dataset = this.attrs.dataset;
    return await createView(
      this.engine,
      this.sqlSource,
      generateSqlWithInternalLayout({
        columns: Object.keys(dataset.schema),
        source: dataset.src,
        ts: 'ts',
        dur: 'dur',
        whereClause: dataset.filter ? filterToQuery(dataset.filter) : undefined,
      }),
    );
  }

  getSqlSource(): string {
    return this.sqlSource;
  }

  getDataset(): Dataset {
    return this.attrs.dataset;
  }

  detailsPanel(sel: TrackEventSelection): TrackEventDetailsPanel | undefined {
    // This type assertion is required as a temporary patch while the specifics
    // of selection details are being worked out. Eventually we will change the
    // selection details to be purely based on dataset, but there are currently
    // some use cases preventing us from doing so. For now, this type assertion
    // is safe as we know we just returned the entire row from from
    // getSelectionDetails() so we know it must at least implement the row's
    // type `T`.

    if (this.attrs.detailsPanel) {
      return this.attrs.detailsPanel(sel as unknown as T);
    } else {
      // Rationale for the assertIsInstance: ThreadSliceDetailsPanel requires a
      // TraceImpl (because of flows) but here we must take a Trace interface,
      // because this class is exposed to plugins (which see only Trace).
      return new ThreadSliceDetailsPanel(
        assertIsInstance(this.trace, TraceImpl),
      );
    }
  }

  override async getSelectionDetails(
    id: number,
  ): Promise<TrackEventDetails | undefined> {
    const {trace, dataset} = this.attrs;
    const result = await trace.engine.query(`
      SELECT *
      FROM (${dataset.query()})
      WHERE id = ${id}
    `);
    const row = result.maybeFirstRow(dataset.schema);
    if (!row) return undefined;
    return {
      ...row,
      ts: Time.fromRaw(row.ts),
      dur: row.dur,
    };
  }

  override onUpdatedSlices(slices: Slice[]) {
    for (const slice of slices) {
      slice.isHighlighted = slice === this.hoveredSlice;
    }
  }

  getTrackShellButtons() {
    return this.attrs.shellButtons?.();
  }

  onSliceOver(args: OnSliceOverArgs<Slice>) {
    const {title, dur, flags} = args.slice;
    let duration;
    if (flags & SLICE_FLAGS_INCOMPLETE) {
      duration = 'Incomplete';
    } else if (flags & SLICE_FLAGS_INSTANT) {
      duration = 'Instant';
    } else {
      duration = formatDuration(this.trace, dur);
    }
    args.tooltip = [`${title} - [${duration}]`];

    // TODO(stevegolton): Use attrs.tooltip.
    // if (this.attrs.tooltip) {
    //   args.tooltip = this.attrs.tooltip(row);
    // }
  }
}
