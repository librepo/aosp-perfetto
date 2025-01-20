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

import {STR, STR_NULL} from '../../trace_processor/query_result';
import {Engine} from '../../trace_processor/engine';
import {escapeQuery} from '../../trace_processor/query_utils';
import {rows} from './utils';

/** A model of the scroll timeline. */
export interface ScrollTimelineModel {
  /**
   * The name of the SQL table which contains information about the slices in
   * {@link scroll_timeline_track#ScrollTimelineTrack}.
   *
   * The table has the following columns:
   *
   *   id (LONG): Unique ID of the slice (monotonically increasing). Note that
   *     it cannot joined with any tables in Chrome's tracing stdlib.
   *   ts (TIMESTAMP): Start timestamp of the slice.
   *   dur (DURATION): Duration of the slice.
   *   depth (LONG): Depth of the slice on the track.
   *   name (STRING): Title of the slice.
   *   classification (LONG): Classification of a scroll update for the purposes
   *     of trace visualization. Guaranteed to be one of the values in
   *     {@link ScrollUpdateClassification}.
   *   scroll_update_id (LONG): ID of the `chrome_scroll_update_info` row that
   *     this slice corresponds to. Can be joined with
   *     `chrome_scroll_update_info.id`. In general, multiple rows in `tableName`
   *     correspond to a single row in `chrome_scroll_update_info`.
   *
   * Note: The table contains both:
   *
   *   1. Parent slices for the entire scroll updates (e.g. 'Janky Scroll
   *      Update') and
   *   2. Child slices for the individual stages of the scroll update (e.g.
   *     'GenerationToBrowserMain').
   */
  readonly tableName: string;

  /**
   * A unique identifier of the associated
   * {@link scroll_timeline_track#ScrollTimelineTrack}.
   */
  readonly trackUri: string;

  /** Definitions of the stages of a scroll. */
  readonly stepTemplates: readonly StepTemplate[];
}

/**
 * Definition of a stage of a scroll retrieved from the
 * `chrome_scroll_update_info_step_templates` table.
 */
export interface StepTemplate {
  // The name of a stage of a scroll.
  // WARNING: This could be an arbitrary string so it MUST BE ESCAPED before
  // using in an SQL query.
  readonly stepName: string;
  // The name of the column in `chrome_scroll_update_info` which contains the
  // timestamp of the step. If not null, this is guaranteed to be a valid column
  // name, i.e. it's safe to use inline in an SQL query without any additional
  // sanitization.
  readonly tsColumnName: string | null;
  // The name of the column in `chrome_scroll_update_info` which contains the
  // duration of the step. Null if the stage doesn't have a duration. If not
  // null, this is guaranteed to be a valid column name, i.e. it's safe to use
  // inline in an SQL query without any additional sanitization.
  readonly durColumnName: string | null;
}

/**
 * Classification of a scroll update for the purposes of trace visualization.
 *
 * If a scroll update matches multiple classifications (e.g. janky and
 * inertial), it should be classified with the highest-priority one (e.g.
 * janky). With the exception of `DEFAULT` and `STEP`, the values are sorted in
 * the order of descending priority (i.e. `JANKY` has the highest priority).
 */
export enum ScrollUpdateClassification {
  // None of the other classifications apply.
  DEFAULT = 0,

  // The corresponding frame was janky.
  // See `chrome_scroll_update_input_info.is_janky`.
  JANKY = 1,

  // The input was coalesced into an earlier input's frame.
  // See `chrome_scroll_update_input_info.is_first_scroll_update_in_frame`.
  COALESCED = 2,

  // It's the first scroll update in a scroll.
  // Note: A first scroll update can never be janky.
  // See `chrome_scroll_update_input_info.is_first_scroll_update_in_scroll`.
  FIRST_SCROLL_UPDATE_IN_FRAME = 3,

  // The corresponding scroll was inertial (i.e. a fling).
  INERTIAL = 4,

  // Sentinel value for slices which represent sub-steps of a scroll update.
  STEP = -1,
}

export async function createScrollTimelineModel(
  engine: Engine,
  tableName: string,
  trackUri: string,
): Promise<ScrollTimelineModel> {
  const stepTemplates = Object.freeze(await queryStepTemplates(engine));
  createTable(engine, tableName, stepTemplates);
  return {tableName, trackUri, stepTemplates};
}

/**
 * Creates a Perfetto table named `tableName` representing the slices of a
 * {@link scroll_timeline_track#ScrollTimelineTrack} for a given trace.
 */
async function createTable(
  engine: Engine,
  tableName: string,
  stepTemplates: readonly StepTemplate[],
): Promise<void> {
  // TODO: b/383549233 - Set ts+dur of each scroll update directly based on
  // our knowledge of the scrolling pipeline (as opposed to aggregating over
  // scroll_steps).
  await engine.query(
    `INCLUDE PERFETTO MODULE chrome.chrome_scrolls;
      CREATE PERFETTO TABLE ${tableName} AS
      WITH
        -- Unpivot all ts+dur columns into rows. Each row corresponds to a step
        -- of a particular scroll update. Some of the rows might have null
        -- ts/dur values, which will be filtered out in unordered_slices.
        -- |scroll_steps| = |chrome_scroll_update_info| * |stepTemplates|
        scroll_steps AS (${stepTemplates
          .map(
            (step) => `
              SELECT
                id AS scroll_update_id,
                ${step.tsColumnName ?? 'NULL'} AS ts,
                ${step.durColumnName ?? 'NULL'} AS dur,
                ${escapeQuery(step.stepName)} AS name
              FROM chrome_scroll_update_info`,
          )
          .join(' UNION ALL ')}),
        -- For each scroll update, find its ts+dur by aggregating over all steps
        -- within the scroll update. We're basically trying to find MIN(COL1_ts,
        -- COL2_ts, ..., COLn_ts) and MAX(COL1_ts, COL2_ts, ..., COLn_ts) from
        -- all the various ts columns in chrome_scroll_update_info. The
        -- difficulty is that some of those columns might be null, which is
        -- better handled by the aggregate MIN/MAX functions (which ignore null
        -- values) than the scalar MIN/MAX functions (which return null if any
        -- argument is null). Furthermore, using a COALESCE function with so
        -- many arguments (COL1_ts, COL2_ts, ..., COLn_ts) seems to cause
        -- out-of-memory crashes.
        scroll_update_bounds AS (
          SELECT
            scroll_update_id,
            MIN(ts) AS ts,
            MAX(ts) - MIN(ts) AS dur
          FROM scroll_steps
          WHERE ts IS NOT NULL
          GROUP BY scroll_update_id
        ),
        -- Now that we know the ts+dur of all scroll updates, we can lay them
        -- out efficiently (i.e. assign depths to them to avoid slice overlaps).
        -- We use a custom layout algorithm which aims to lay the scroll updates
        -- out in a sequence of "diagonal stacks" like this:
        --
        --   <--1--> <--3-->
        --      <--2--> <--4-->
        --                 <--5-->
        --
        -- The majority of the layout logic is about calculating the maximum
        -- depths of the stacks. To do this, we first need to find, for each
        -- scroll update U, how many other scroll updates start during U. We'll
        -- call these "forward overlaps of U". Note that U's forward overlaps
        -- don't include U itself. We could do this by comparing every scroll
        -- update with every other scroll update but this would have O(N^2)
        -- complexity. Instead, we transform the scroll updates into a table
        -- containing both endpoints (start and end timestamps) so that we could
        -- then use window functions to reduce the time complexity to
        -- O(N log N).
        scroll_update_endpoints AS (
          SELECT
            scroll_update_id,
            ts,
            dur,
            1 AS is_start
          FROM scroll_update_bounds
          UNION ALL
          SELECT
            scroll_update_id,
            ts + dur AS ts,
            dur,
            0 AS is_start
          FROM scroll_update_bounds
        ),
        -- For each endpoint T, we find how many scroll updates start at T or
        -- earlier.
        scroll_updates_starting_until_endpoint AS (
          SELECT
            scroll_update_id,
            is_start,
            -- To break ties, we make sure that, if scroll_update_endpoints
            -- contains multiple rows with the same timestamp:
            --   1. all start timestamps come before all end timestamps
            --      (to handle zero-duration scroll updates correctly).
            --   2. start timestamps associated with shorter scroll updates come
            --      before start timestamps associated with longer scroll
            --      updates (to ensure a resulting diagonal layout). Similarly
            --      for end timestamps.
            SUM(is_start) OVER (ORDER BY ts ASC, is_start DESC, dur ASC)
              AS count
          FROM
            scroll_update_endpoints
        ),
        -- Find the number of forward overlaps of each scroll update and sort
        -- the scroll updates in the order we'd like to lay them out.
        ordered_scroll_updates AS (
          SELECT
            bounds.scroll_update_id,
            bounds.ts,
            bounds.dur,
            ROW_NUMBER() OVER (ORDER BY bounds.ts ASC, bounds.dur ASC)
              AS order_id,
            end.count - start.count AS forward_overlaps
          FROM scroll_update_bounds AS bounds
          JOIN scroll_updates_starting_until_endpoint AS start
            ON start.scroll_update_id = bounds.scroll_update_id
            AND start.is_start = 1
          JOIN scroll_updates_starting_until_endpoint AS end
            ON end.scroll_update_id = bounds.scroll_update_id
            AND end.is_start = 0
        ),
        scroll_update_layouts AS (
          -- We're now ready to start laying out the scroll update slices in
          -- diagonal stacks. The high-level idea here is that we want to
          -- partition ordered_scroll_updates into diagonal stacks such that the
          -- maximum depth of each stack is equal to the maximum number of
          -- forward overlaps of scroll updates within the stack. Note that
          -- depth is 0-based so a stack containing N scroll updates will have a
          -- maximum depth N - 1. For example, given scroll updates with the
          -- following start and end timestamps:
          --
          --               0 1 2 3 4 5 6 7 8 9
          --   U1: [0, 1]  <->
          --   U2: [2, 5]      <----->
          --   U3: [3, 6]        <----->
          --   U4: [4, 8]          <------->
          --   U5: [7, 8]                <->
          --   U6: [7, 9]                <--->
          --
          -- Their respective forward overlaps are:
          --
          --   U1: 0 (no other scroll updates start during U1)
          --   U2: 2 (U3 and U4 start during U2)
          --   U3: 1 (U4 starts during U3)
          --   U4: 2 (U5 and U6 start during U4)
          --   U5: 1 (U6 starts during U5)
          --   U6: 0 (no other scroll updates start during U6)
          --
          -- So they should be partitioned into the following three stacks:
          --
          --  {U1} (maximum depth = max(0) = 0)
          --  {U2, U3, U4} (maximum depth = max(2, 1, 2) = 2)
          --  {U5, U6} (maximum depth = max(1, 0) = 1)
          --
          -- We take a recursive approach where we iterate over the scroll
          -- updates one-by-one. We always add the current scroll update to the
          -- current stack and then decide if it's time to start a new stack for
          -- the next scroll update. Each row of the resulting table represents
          -- one iteration step:
          --
          --   order_id: The ID of the current scroll update in
          --     ordered_scroll_updates.
          --   depth: The calculated depth of the current scroll update.
          --   required_stack_depth: The required maximum depth of the current
          --     stack based on the forward overlaps of all previous scroll
          --     updates in the current stack. Note: it doesn't take into
          --     account the forward overlaps of the current scroll update.
          --
          -- The example above yields the following iteration sequence:
          --
          --   | order_id | depth | required_stack_depth |
          --   |----------|-------|----------------------|
          --   |        1 |     0 |                    0 |
          --   |        2 |     0 |                    0 |
          --   |        3 |     1 |                    2 |
          --   |        4 |     2 |                    2 |
          --   |        5 |     0 |                    1 |
          --   |        6 |     1 |                    1 |
          --
          -- which corresponds to the following layout of the scroll updates:
          --
          --   0 1 2 3 4 5 6 7 8 9
          --   <1> <--2-->   <5>
          --         <--3--> <-6->
          --           <---4--->
          --
          -- It remains an open question whether this algorithm can be
          -- implemented efficiently without recursion.
          WITH RECURSIVE iteration AS (
            -- Base case: the first scroll update in the trace, which we know
            -- will be placed at depth=0.
            SELECT
              1 AS order_id,
              0 AS depth,
              0 AS required_stack_depth
            UNION ALL
            -- Recursive case: it has already been decuded that the current
            -- scroll update (order_id) should be included in the current stack.
            -- The CASE statements below are deciding whether the next scroll
            -- update (order_id + 1) should also be included in the current
            -- stack or start a new stack.
            SELECT
              order_id + 1 AS order_id,
              CASE
                -- As mentioned above, required_stack_depth doesn't take into
                -- account the forward overlaps of the current scroll update.
                -- That's why we're using MAX(required_stack_depth,
                -- forward_overlaps) everywhere. If the maximum depth of the
                -- current stack (i.e. current scroll update's depth) is already
                -- equal to the maximum forward overlaps of all scroll updates
                -- in the stack, add the next scroll update to a new stack.
                WHEN depth >= MAX(required_stack_depth, forward_overlaps)
                  THEN 0
                -- Otherwise, continue piling on top of the current stack.
                ELSE depth + 1
              END AS depth,
              CASE
                WHEN depth >= MAX(required_stack_depth, forward_overlaps)
                  THEN forward_overlaps
                ELSE MAX(required_stack_depth, forward_overlaps)
              END AS previous_group_max
            FROM ordered_scroll_updates JOIN iteration USING(order_id)
          )
          SELECT
            scroll_update_id,
            ts,
            dur,
            depth
          FROM ordered_scroll_updates JOIN iteration USING(order_id)
        ),
        -- We interleave the top-level scroll update slices (at even depths) and
        -- their constituent step slices (at odd depths).
        unordered_slices AS (
          SELECT
            scroll_update_layouts.ts,
            scroll_update_layouts.dur,
            2 * scroll_update_layouts.depth AS depth,
            -- Combine all applicable scroll update classifications into the
            -- name. For example, if a scroll update is both janky and inertial,
            -- its name will be name 'Janky Inertial Scroll Update'.
            CONCAT_WS(
              ' ',
              IIF(chrome_scroll_update_info.is_janky, 'Janky', NULL),
              IIF(
                chrome_scroll_update_info.is_first_scroll_update_in_scroll,
                'First',
                NULL
              ),
              IIF(
                NOT chrome_scroll_update_info.is_first_scroll_update_in_frame,
                'Coalesced',
                NULL
              ),
              IIF(chrome_scroll_update_info.is_inertial, 'Inertial', NULL),
              'Scroll Update'
            ) AS name,
            -- Pick the highest-priority applicable scroll update
            -- classification. For example, if a scroll update is both janky and
            -- inertial, classify it as janky.
            CASE
              WHEN chrome_scroll_update_info.is_janky
                THEN ${ScrollUpdateClassification.JANKY}
              WHEN chrome_scroll_update_info.is_first_scroll_update_in_scroll
                THEN ${ScrollUpdateClassification.FIRST_SCROLL_UPDATE_IN_FRAME}
              WHEN NOT chrome_scroll_update_info.is_first_scroll_update_in_frame
                THEN ${ScrollUpdateClassification.COALESCED}
              WHEN chrome_scroll_update_info.is_inertial
                THEN ${ScrollUpdateClassification.INERTIAL}
              ELSE ${ScrollUpdateClassification.DEFAULT}
            END AS classification,
            scroll_update_layouts.scroll_update_id
          FROM scroll_update_layouts
          JOIN chrome_scroll_update_info
          ON scroll_update_layouts.scroll_update_id
            = chrome_scroll_update_info.id
          UNION ALL
          SELECT
            scroll_steps.ts,
            MAX(scroll_steps.dur, 0) AS dur,
            2 * scroll_update_layouts.depth + 1 AS depth,
            scroll_steps.name,
            ${ScrollUpdateClassification.STEP} AS classification,
            scroll_update_layouts.scroll_update_id
          FROM scroll_steps
          JOIN scroll_update_layouts USING(scroll_update_id)
          WHERE scroll_steps.ts IS NOT NULL AND scroll_steps.dur IS NOT NULL
        )
      -- Finally, we sort all slices chronologically and assign them
      -- monotonically increasing IDs. Note that we cannot reuse
      -- chrome_scroll_update_info.id (not even for the top-level scroll update
      -- slices) because Perfetto slice IDs must be 32-bit unsigned integers.
      SELECT
        ROW_NUMBER() OVER (ORDER BY ts ASC) AS id,
        *
      FROM unordered_slices
      ORDER BY ts ASC`,
  );
}

/**
 * Queries scroll step templates from
 * `chrome_scroll_update_info_step_templates`.
 *
 * This function sanitizes the column names `StepTemplate.ts_column_name` and
 * `StepTemplate.dur_column_name`. Unless null, the returned column names are
 * guaranteed to be valid column names of `chrome_scroll_update_info`.
 */
async function queryStepTemplates(engine: Engine): Promise<StepTemplate[]> {
  // Use a set for faster lookups.
  const columnNames = new Set(
    await queryChromeScrollUpdateInfoColumnNames(engine),
  );
  const stepTemplatesResult = await engine.query(`
      INCLUDE PERFETTO MODULE chrome.chrome_scrolls;
      SELECT
        step_name,
        ts_column_name,
        dur_column_name
      FROM chrome_scroll_update_info_step_templates;`);
  return rows(stepTemplatesResult, {
    step_name: STR,
    ts_column_name: STR_NULL,
    dur_column_name: STR_NULL,
  }).map(
    // We defensively verify that the column names actually exist in the
    // `chrome_scroll_update_info` table. We do this because we cannot update
    // the `chrome_scroll_update_info` table and this plugin atomically
    // (`chrome_scroll_update_info` is a part of the Chrome tracing stdlib,
    // whose source of truth is in the Chromium repository).
    (row) => ({
      stepName: row.step_name,
      tsColumnName: checkColumnNameIsValidOrReturnNull(
        row.ts_column_name,
        columnNames,
        'Invalid ts_column_name in chrome_scroll_update_info_step_templates',
      ),
      durColumnName: checkColumnNameIsValidOrReturnNull(
        row.dur_column_name,
        columnNames,
        'Invalid dur_column_name in chrome_scroll_update_info_step_templates',
      ),
    }),
  );
}

/** Returns the names of columns of the `chrome_scroll_update_info` table. */
async function queryChromeScrollUpdateInfoColumnNames(
  engine: Engine,
): Promise<string[]> {
  // See https://www.sqlite.org/pragma.html#pragfunc and
  // https://www.sqlite.org/pragma.html#pragma_table_info for more information
  // about `pragma_table_info`.
  const columnNamesResult = await engine.query(`
      INCLUDE PERFETTO MODULE chrome.chrome_scrolls;
      SELECT name FROM pragma_table_info('chrome_scroll_update_info');`);
  return rows(columnNamesResult, {name: STR}).map((row) => row.name);
}

/**
 * If `allowedColumnNames` contains `columnName`, returns `columnName`.
 * Otherwise, returns null.
 */
function checkColumnNameIsValidOrReturnNull(
  columnName: string | null,
  allowedColumnNames: Set<string>,
  errorMessagePrefix: string,
): string | null {
  if (columnName == null || allowedColumnNames.has(columnName)) {
    return columnName;
  } else {
    console.error(
      `${errorMessagePrefix}: ${columnName}
      (allowed column names: ${Array.from(allowedColumnNames).join(', ')})`,
    );
    return null;
  }
}
