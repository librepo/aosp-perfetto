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


// Definition of the SQL table to be displayed in the SQL table widget,
// including the semantic definitions of the columns (e.g. timestamp
// column which requires special formatting). Also note that some of the
// columns require other columns for advanced display features (e.g. timestamp
// and duration taken together define "a time range", which can be used for
// additional filtering.

// Common properties for all columns.
interface SqlTableColumnBase {
  // Name of the column in the SQL table.
  name: string;
  // Display name of the column in the UI.
  displayName?: string;
  // Whether the column should be hidden by default.
  startsHidden?: boolean;
}

// Column displaying ids into the `slice` table. Requires the ts, dur and
// track_id columns to be able to display the value, including the
// "go-to-slice-on-click" functionality.
export interface SliceIdColumn extends SqlTableColumnBase {
  type: 'slice_id';
  ts: string;
  dur: string;
  trackId: string;
}

// Column displaying timestamps.
export interface TimestampColumn extends SqlTableColumnBase {
  type: 'timestamp';
}

// Column displaying durations.
export interface DurationColumn extends SqlTableColumnBase {
  type: 'duration';
}

// Column displaying thread durations.
export interface ThreadDurationColumn extends SqlTableColumnBase {
  type: 'thread_duration';
}

// Column corresponding to an arg_set_id. Will never be directly displayed,
// but will allow the user select an argument to display from the arg_set.
export interface ArgSetIdColumn extends SqlTableColumnBase {
  type: 'arg_set_id';
}

// Basic column for display underlying sqlite values without any special
// handling.
export interface ValueColumn extends SqlTableColumnBase {
  type?: 'value';
}

export type SqlTableColumn = SliceIdColumn|TimestampColumn|DurationColumn|
    ThreadDurationColumn|ArgSetIdColumn|ValueColumn;

export interface SqlTableDescription {
  readonly imports?: string[];
  name: string;
  columns: SqlTableColumn[];
}
