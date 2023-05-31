--
-- Copyright 2023 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.
--

SELECT IMPORT("common.slices");

-- Returns the mojo ipc hash for a given task, looking it up from the
-- argument of descendant ScopedSetIpcHash slice.
-- This is relevant only for the older Chrome traces, where mojo IPC
-- hash was reported in a separate ScopedSetIpcHash slice.
SELECT CREATE_FUNCTION(
  'INTERNAL_EXTRACT_MOJO_IPC_HASH(slice_id INT)',
  'INT',
  '
    SELECT EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.ipc_hash")
    FROM descendant_slice($slice_id)
    WHERE name="ScopedSetIpcHash"
    ORDER BY id
    LIMIT 1
  '
);

-- Returns the frame type (main frame vs subframe) for key navigation tasks
-- which capture the associated RenderFrameHost in an argument.
SELECT CREATE_FUNCTION(
  'INTERNAL_EXTRACT_FRAME_TYPE(slice_id INT)',
  'INT',
  '
    SELECT EXTRACT_ARG(arg_set_id, "render_frame_host.frame_type")
    FROM descendant_slice($slice_id)
    WHERE name IN ("RenderFrameHostImpl::BeginNavigation",
        "RenderFrameHostImpl::DidCommitProvisionalLoad",
        "RenderFrameHostImpl::DidCommitSameDocumentNavigation",
        "RenderFrameHostImpl::DidStopLoading")
    LIMIT 1
  '
);

-- Human-readable aliases for a few key navigation tasks.
SELECT CREATE_FUNCTION(
  'INTERNAL_HUMAN_READABLE_NAVIGATION_TASK_NAME(task_name STRING)',
  'STRING',
  'SELECT
    CASE
      WHEN $task_name = "content.mojom.FrameHost message (hash=2168461044)"
        THEN "FrameHost::BeginNavigation"
      WHEN $task_name = "content.mojom.FrameHost message (hash=3561497419)"
        THEN "FrameHost::DidCommitProvisionalLoad"
      WHEN $task_name = "content.mojom.FrameHost message (hash=1421450774)"
        THEN "FrameHost::DidCommitSameDocumentNavigation"
      WHEN $task_name = "content.mojom.FrameHost message (hash=368650583)"
        THEN "FrameHost::DidStopLoading"
    END
  '
);

-- Takes a task name and formats it correctly for scheduler tasks.
SELECT CREATE_FUNCTION(
  'INTERNAL_FORMAT_SCHEDULER_TASK_NAME(task_name STRING)',
  'STRING',
  'SELECT
    printf("RunTask(posted_from=%s)", $task_name)
  '
);

-- Takes the category and determines whether it is "Java" only, as opposed to
-- "toplevel,Java".
SELECT CREATE_FUNCTION(
  'INTERNAL_JAVA_NOT_TOP_LEVEL_CATEGORY(category STRING)',
  'BOOL',
  'SELECT
    $category GLOB "*Java*" AND $category not GLOB "*toplevel*"
  '
);

-- Takes the category and determines whether is any valid
-- toplevel category or combination of categories.
SELECT CREATE_FUNCTION(
  'INTERNAL_ANY_TOP_LEVEL_CATEGORY(category STRING)',
  'BOOL',
  'SELECT
    $category IN ("toplevel", "toplevel,viz", "toplevel,Java")
  '
);

-- Get task type for a given task kind.
SELECT CREATE_FUNCTION(
  'INTERNAL_GET_JAVA_VIEWS_TASK_TYPE(kind STRING)',
  'STRING',
    'SELECT
      (CASE $kind
        WHEN "Choreographer" THEN "choreographer"
        WHEN "SingleThreadProxy::BeginMainFrame" THEN "ui_thread_begin_main_frame"
      END)
    '
);

-- Given the id of the "post task" / "send message" slice and the timestamp when the task started
-- running, compute the delay as well as utid / thread name of the PostTask.
SELECT CREATE_VIEW_FUNCTION('INTERNAL_GET_POST_TASK_INFO(post_task_slice_id INT, run_task_ts INT)',
  'scheduling_delay INT, post_task_utid INT, post_task_thread_name STRING',
  '
    SELECT
      $run_task_ts - post_task.ts as scheduling_delay,
      thread.utid as post_task_utid,
      thread.name as post_task_thread_name
    FROM slice post_task
    JOIN thread_track on post_task.track_id = thread_track.id
    JOIN thread using (utid)
    WHERE post_task.id = $post_task_slice_id
  ');

-- This is a copy of the |flow| table with indexes for faster access.
-- TODO(altimin): Remove this once Trace Processor supports caching columns.
CREATE TABLE internal_indexed_flow_for_chrome_tasks AS
SELECT * FROM flow;

CREATE INDEX internal_indexed_flow_for_chrome_tasks_id_idx ON internal_indexed_flow_for_chrome_tasks(id);
CREATE INDEX internal_indexed_flow_for_chrome_tasks_slice_in_idx ON internal_indexed_flow_for_chrome_tasks(slice_in);
CREATE INDEX internal_indexed_flow_for_chrome_tasks_slice_out_idx ON internal_indexed_flow_for_chrome_tasks(slice_out);

-- Returns slice_id for PostTask for this scheduler task / SendMessage for this
-- mojo message.
SELECT CREATE_FUNCTION('INTERNAL_INCOMING_FLOW_SLICE_ID(slice_id INT)', 'INT',
  '
  SELECT
    f.slice_out
  FROM internal_indexed_flow_for_chrome_tasks f
  WHERE f.slice_in = $slice_id
  LIMIT 1
');

-- All slices corresponding to mojo messages.
--
-- @column STRING interface_name    Name of the IPC interface.
-- @column INT ipc_hash             Hash of a message name.
-- @column STRING message_type      Either 'message' or 'reply'.
-- @column INT id                   Slice id.
--
-- Note: this might include messages received within a sync mojo call.
-- TODO(altimin): This should use EXTEND_TABLE when it becomes available.
CREATE TABLE internal_chrome_mojo_slices AS
WITH
-- Select all new-style (post crrev.com/c/3270337) mojo slices and
-- generate |task_name| for them.
-- If extended tracing is enabled, the slice name will have the full method
-- name (i.e. "Receive content::mojom::FrameHost::DidStopLoading") and we
-- should use it as a full name.
-- If extended tracing is not enabled, we should include the interface name
-- and method hash into the full name.
new_mojo_slices AS (
  SELECT
    EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.mojo_interface_tag") AS interface_name,
    EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.ipc_hash") AS ipc_hash,
    INTERNAL_INCOMING_FLOW_SLICE_ID(id) as send_message_slice_id,
    CASE name
      WHEN "Receive mojo message" THEN "message"
      WHEN "Receive mojo reply" THEN "reply"
    END AS message_type,
    id
  FROM slice
  WHERE
    category GLOB '*toplevel*'
    AND name GLOB 'Receive *'
),
-- Select old-style slices for channel-associated mojo events.
old_associated_mojo_slices AS (
  SELECT
    name AS interface_name,
    INTERNAL_EXTRACT_MOJO_IPC_HASH(id) AS ipc_hash,
    NULL as send_message_slice_id,
    "message" AS message_type,
    id
  FROM slice
  WHERE
    category GLOB "*mojom*"
    AND name GLOB '*.mojom.*'
),
-- Select old-style slices for non-(channel-associated) mojo events.
old_non_associated_mojo_slices AS (
  SELECT
    COALESCE(
      EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.watcher_notify_interface_tag"),
      EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.mojo_interface_tag")
    ) AS interface_name,
    INTERNAL_EXTRACT_MOJO_IPC_HASH(id) AS ipc_hash,
    NULL as send_message_slice_id,
    "message" AS message_type,
    id
  FROM slice
  WHERE
    category GLOB "*toplevel*" AND name = "Connector::DispatchMessage"
)
-- Merge all mojo slices.
SELECT * FROM new_mojo_slices
UNION ALL
SELECT * FROM old_associated_mojo_slices
UNION ALL
SELECT * FROM old_non_associated_mojo_slices;

-- As we lookup by ID on |internal_chrome_mojo_slices| table, add an index on
-- id to make lookups fast.
CREATE INDEX internal_chrome_mojo_slices_idx ON internal_chrome_mojo_slices(id);

-- This table contains a list of slices corresponding to the _representative_
-- Chrome Java view operations.
-- These are the outermost Java view slices after filtering out generic framework views
-- (like FitWindowsLinearLayout) and selecting the outermost slices from the remaining ones.
--
-- @column id INT                       Slice id.
-- @column ts INT                       Timestamp.
-- @column dur INT                      Duration.
-- @column name STRING                  Name of the view.
-- @column is_software_screenshot BOOL  Whether this slice is a part of non-accelerated
--                                      capture toolbar screenshot.
-- @column is_hardware_screenshot BOOL  Whether this slice is a part of accelerated
--                                      capture toolbar screenshot.
CREATE TABLE internal_chrome_java_views AS
WITH
-- .draw, .onLayout and .onMeasure parts of the java view names don't add much, strip them.
java_slices_with_trimmed_names AS (
  SELECT
    id,
    REPLACE(
      REPLACE(
        REPLACE(
          REPLACE(
            REPLACE(
              s1.name,
              ".draw", ""),
            ".onLayout", ""),
          ".onMeasure", ""),
        ".Layout", ""),
      ".Measure", "") AS name,
      ts,
      dur
    FROM
      slice s1
    -- Ensure that toplevel Java slices are not included, as they may be logged
    -- with either category = "toplevel" or category = "toplevel,Java".
    -- Also filter out the zero duration slices as an attempt to reduce noise as
    -- "Java" category contains misc events (as it's hard to add new categories).
    WHERE INTERNAL_JAVA_NOT_TOP_LEVEL_CATEGORY(category) AND dur > 0
  ),
  -- We filter out generic slices from various UI frameworks which don't tell us much about
  -- what exactly this view is doing.
  interesting_java_slices AS (
    SELECT
      id, name, ts, dur
    FROM java_slices_with_trimmed_names
    WHERE NOT name IN (
      -- AndroidX.
      "FitWindowsFrameLayout",
      "FitWindowsLinearLayout",
      "ContentFrameLayout",
      "CoordinatorLayout",
      -- Other non-Chrome UI libraries.
      "ComponentHost",
      -- Generic Chrome frameworks.
      "CompositorView:finalizeLayers",
      "CompositorViewHolder",
      "CompositorViewHolder:layout",
      "CompositorViewHolder:updateContentViewChildrenDimension",
      "CoordinatorLayoutForPointer",
      "OptimizedFrameLayout",
      "ViewResourceAdapter:getBitmap",
      "ViewResourceFrameLayout",
      -- Non-specific Chrome slices.
      "AppCompatImageButton",
      "ScrollingBottomViewResourceFrameLayout",
      -- Screenshots get their custom annotations below.
      "ViewResourceAdapter:captureWithHardwareDraw",
      "ViewResourceAdapter:captureWithSoftwareDraw",
      -- Non-bytecode generated slices.
      "LayoutDriver:onUpdate"
    )
)
SELECT
  s1.*,
  -- While the parent slices are too generic to be used by themselves,
  -- they can provide some useful metadata.
  HAS_PARENT_SLICE_WITH_NAME(
    s1.id,
    "ViewResourceAdapter:captureWithSoftwareDraw"
  ) AS is_software_screenshot,
  HAS_PARENT_SLICE_WITH_NAME(
    s1.id,
    "ViewResourceAdapter:captureWithHardwareDraw"
  ) AS is_hardware_screenshot
FROM interesting_java_slices s1
-- We select "outermost" interesting slices: interesting slices which
-- do not another interesting slice in their parent chain.
WHERE (SELECT count()
  FROM ancestor_slice(s1.id) s2
  JOIN interesting_java_slices s3 ON s2.id = s3.id) = 0;

-- A list of slices corresponding to operations on interesting (non-generic)
-- Chrome Java views. The view is considered interested if it's not a system
-- (ContentFrameLayout) or generic library (CompositorViewHolder) views.
--
-- @column filtered_name                Name of the view.
-- @column is_software_screenshot BOOL  Whether this slice is a part of non-accelerated
--                                      capture toolbar screenshot.
-- @column is_hardware_screenshot BOOL  Whether this slice is a part of accelerated
--                                      capture toolbar screenshot.
-- TODO(altimin): Add "columns_from slice" annotation.
-- TODO(altimin): convert this to EXTEND_TABLE when it becomes available.
CREATE VIEW chrome_java_views AS
SELECT
  java_view.name AS filtered_name,
  java_view.is_software_screenshot,
  java_view.is_hardware_screenshot,
  slice.*
FROM internal_chrome_java_views java_view
JOIN slice USING (id);

-- A list of Choreographer tasks (Android frame generation) in Chrome.
CREATE VIEW internal_chrome_choreographer_tasks
AS
SELECT
  id,
  "Choreographer" AS kind,
  ts,
  dur,
  name
FROM slice
WHERE
  name GLOB "Looper.dispatch: android.view.Choreographer$FrameHandler*";

-- Extract task's posted_from information from task's arguments.
SELECT CREATE_FUNCTION('INTERNAL_GET_POSTED_FROM(arg_set_id INT)', 'STRING',
  '
  WITH posted_from as (
    SELECT
      EXTRACT_ARG($arg_set_id, "task.posted_from.file_name") AS file_name,
      EXTRACT_ARG($arg_set_id, "task.posted_from.function_name") AS function_name
  )
  SELECT
    file_name || ":" || function_name as posted_from
  FROM posted_from;
  ');

-- Selects the BeginMainFrame slices (which as posted from ScheduledActionSendBeginMainFrame),
-- used for root-level processing. In top-level/Java based slices, these will correspond to the
-- ancestor of descendant slices; in long-task tracking, these tasks will be
-- on a custom track and will need to be associated with children by timestamp
-- and duration. Corresponds with the Choreographer root slices in
-- chrome_choreographer_tasks below.
--
-- Schema:
-- @column is            The slice id.
-- @column kind          The type of Java slice.
-- @column ts            The timestamp of the slice.
-- @column name          The name of the slice.
SELECT CREATE_VIEW_FUNCTION(
  'INTERNAL_SELECT_BEGIN_MAIN_FRAME_JAVA_SLICES(name STRING)',
  'id INT, kind STRING, ts LONG, dur LONG, name STRING',
  'SELECT
      id,
      "SingleThreadProxy::BeginMainFrame" AS kind,
      ts,
      dur,
      name
    FROM slice
    WHERE
      (name = $name
        AND INTERNAL_GET_POSTED_FROM(arg_set_id) =
            "cc/trees/single_thread_proxy.cc:ScheduledActionSendBeginMainFrame")
  '
);

-- A list of Chrome tasks which were performing operations with Java views,
-- together with the names of the these views.
-- @column id INT            Slice id.
-- @column kind STRING       Type of the task.
-- @column java_views STRING Concatenated names of Java views used by the task.
CREATE VIEW internal_chrome_slices_with_java_views AS
WITH
  -- Select UI thread BeginMainFrames (which are Chrome scheduler tasks) and
  -- Choreographer frames (which are looper tasks).
  root_slices AS (
    SELECT id, kind
    FROM INTERNAL_SELECT_BEGIN_MAIN_FRAME_JAVA_SLICES('ThreadControllerImpl::RunTask')
    UNION ALL
    SELECT id, kind FROM internal_chrome_choreographer_tasks
  ),
  -- Intermediate step to allow us to sort java view names.
  root_slice_and_java_view_not_grouped AS (
    SELECT
      s1.id, s1.kind, s3.name AS java_view_name
    FROM root_slices s1
    JOIN descendant_slice(s1.id) s2
    JOIN internal_chrome_java_views s3 ON s2.id = s3.id
  )
SELECT
  s1.id,
  s1.kind,
  GROUP_CONCAT(DISTINCT s2.java_view_name) AS java_views
FROM root_slices s1
LEFT JOIN root_slice_and_java_view_not_grouped s2 USING (id)
GROUP BY s1.id;

-- A list of tasks executed by Chrome scheduler.
CREATE TABLE internal_chrome_scheduler_tasks AS
SELECT
  id,
  INTERNAL_INCOMING_FLOW_SLICE_ID(id) AS post_task_slice_id
FROM slice
WHERE
  category GLOB "*toplevel*"
  AND (name = "ThreadControllerImpl::RunTask" OR name = "ThreadPool_RunTask")
ORDER BY id;

-- A list of tasks executed by Chrome scheduler.
--
-- @column id                    Slice id.
-- @column name                  Name of the task.
-- @column ts                    Timestamp.
-- @column dur                   Duration.
-- @column utid                  Utid of the thread this task run on.
-- @column thread_name           Name of the thread this task run on.
-- @column upid                  Upid of the process of this task.
-- @column process_name          Name of the process of this task.
-- @column post_task_slice_id    Slice id corresponding to the PostTask call.
-- @column scheduling_delay      Delta between when the task was posted and when
--                               it was run.
-- @column post_task_utid        Utid of the thread which posted the task.
-- @column post_task_thread_name Name of the thread which posted the task.
-- @column slice_name            Name of the corresponding slice.
-- @column track_id              Same as slice.track_id.
-- @column depth                 Same as slice.depth.
-- @column parent_id             Same as slice.parent_id.
-- @column arg_set_id            Same as slice.arg_set_id.
-- @column thread_ts             Same as slice.thread_ts.
-- @column thread_dur            Same as slice.thread_dur.
-- @column posted_from           Source location where the PostTask was called.
CREATE VIEW chrome_scheduler_tasks AS
SELECT
  task.id,
  "chrome_scheduler_tasks" as type,
  INTERNAL_FORMAT_SCHEDULER_TASK_NAME(
    INTERNAL_GET_POSTED_FROM(slice.arg_set_id)) as name,
  slice.ts,
  slice.dur,
  thread.utid,
  thread.name as thread_name,
  process.upid,
  process.name as process_name,
  task.post_task_slice_id,
  post_task.scheduling_delay,
  post_task.post_task_utid,
  post_task.post_task_thread_name,
  slice.track_id,
  slice.category,
  slice.name as slice_name,
  slice.depth,
  slice.parent_id,
  slice.arg_set_id,
  slice.thread_ts,
  slice.thread_dur,
  INTERNAL_GET_POSTED_FROM(slice.arg_set_id) as posted_from
FROM internal_chrome_scheduler_tasks task
JOIN slice using (id)
JOIN thread_track on slice.track_id = thread_track.id
JOIN thread using (utid)
JOIN process using (upid)
LEFT JOIN INTERNAL_GET_POST_TASK_INFO(task.post_task_slice_id, slice.ts) post_task
ORDER BY task.id;

-- Select the slice that might be the descendant mojo slice for the given task
-- slice if it exists.
SELECT CREATE_FUNCTION('INTERNAL_GET_DESCENDANT_MOJO_SLICE_CANDIDATE(slice_id INT)', 'INT',
  '
    SELECT
      id
    FROM descendant_slice($slice_id)
    WHERE
      -- The tricky case here is dealing with sync mojo IPCs: we do not want to
      -- pick up sync IPCs when we are in a non-IPC task.
      -- So we look at all toplevel events and pick up the first one:
      -- for sync mojo messages, it will be "Send mojo message", which then
      -- will fail.
      -- Some events are excluded as they can legimately appear under "RunTask"
      -- before "Receive mojo message".
      category GLOB "*toplevel*" AND
      name NOT IN (
        "SimpleWatcher::OnHandleReady",
        "MessagePipe peer closed")
    ORDER by depth, ts
    LIMIT 1
  ');

SELECT CREATE_VIEW_FUNCTION('INTERNAL_DESCENDANT_MOJO_SLICE(slice_id INT)',
'task_name STRING, send_message_slice_id INT, scheduling_delay INT',
'
SELECT
  printf("%s %s (hash=%d)",
    receive_message.interface_name,
    receive_message.message_type,
    receive_message.ipc_hash
  ) AS task_name,
  receive_message.send_message_slice_id,
  send_message.scheduling_delay
FROM slice task
JOIN internal_chrome_mojo_slices receive_message
  ON receive_message.id = INTERNAL_GET_DESCENDANT_MOJO_SLICE_CANDIDATE($slice_id)
LEFT JOIN INTERNAL_GET_POST_TASK_INFO(receive_message.send_message_slice_id, task.ts) send_message
WHERE task.id = $slice_id
');

-- A list of "Chrome tasks": top-level execution units (e.g. scheduler tasks /
-- IPCs / system callbacks) run by Chrome. For a given thread, the tasks
-- will not intersect.
--
-- @column task_name STRING       Name for the given task.
-- @column task_type STRING       Type of the task (e.g. "scheduler").
-- @column post_task_slice_id INT Id of the slice which created this task. It will be used to
--                                compute the "parent task" in the next pass.
-- @column scheduling_delay INT   Delay between when the task was created and when it was run.
--
-- Step 1 computes the list of tasks.
-- Step 2 resolves the parent task ids.
CREATE TABLE internal_chrome_tasks_step1 AS
WITH
-- Select slices from "toplevel" category which do not have another
-- "toplevel" slice as ancestor. The possible cases include sync mojo messages
-- and tasks in nested runloops. Toplevel events may also be logged as with
-- the Java category.
non_embedded_toplevel_slices AS (
  SELECT * FROM slice
  WHERE
    INTERNAL_ANY_TOP_LEVEL_CATEGORY(category)
    AND (SELECT count() FROM ancestor_slice(slice.id) anc
      WHERE anc.category GLOB "*toplevel*" or anc.category GLOB "*toplevel.viz*") = 0
),
-- Select slices from "Java" category which do not have another "Java" or
-- "toplevel" slice as parent. In the longer term they should probably belong
-- to "toplevel" category as well, but for now this will have to do. Ensure
-- that "Java" slices do not include "toplevel" slices as those would be
-- handled elsewhere.
non_embedded_java_slices AS (
  SELECT
    id,
    name AS task_name,
    "java" as task_type,
    NULL as post_task_slice_id,
    NULL as scheduling_delay
  FROM slice s
  WHERE
    INTERNAL_JAVA_NOT_TOP_LEVEL_CATEGORY(category)
    AND (SELECT count()
      FROM ancestor_slice(s.id) s2
      WHERE s2.category GLOB "*toplevel*" OR s2.category GLOB "*Java*") = 0
),
-- Generate full names for tasks with java views.
java_views_tasks AS (
  SELECT
    id,
    printf('%s(java_views=%s)', kind, java_views) AS task_name,
    INTERNAL_GET_JAVA_VIEWS_TASK_TYPE(kind) AS task_type
  FROM internal_chrome_slices_with_java_views
),
scheduler_tasks AS (
  SELECT
    id,
    name as task_name,
    "scheduler" as task_type,
    post_task_slice_id,
    scheduling_delay
  FROM chrome_scheduler_tasks
),
-- Select scheduler tasks which are used to run mojo messages and use the mojo names
-- as full names for these slices.
-- We restrict this to specific scheduler tasks which are expected to run mojo
-- tasks due to sync mojo events, which also emit similar events.
scheduler_tasks_with_mojo AS (
  SELECT
    -- We use the "RunTask" as the task, and pick up the name from its child
    -- "Receive mojo message" event.
    task.id,
    receive_message.task_name,
    "mojo" AS task_type,
    receive_message.scheduling_delay,
    receive_message.send_message_slice_id as post_task_slice_id
  FROM
    chrome_scheduler_tasks task
  JOIN INTERNAL_DESCENDANT_MOJO_SLICE(task.id) receive_message
  WHERE
    task.posted_from IN (
      "mojo/public/cpp/system/simple_watcher.cc:Notify",
      "mojo/public/cpp/system/simple_watcher.cc:ArmOrNotify",
      "mojo/public/cpp/bindings/lib/connector.cc:PostDispatchNextMessageFromPipe",
      "ipc/ipc_mojo_bootstrap.cc:Accept")
),
navigation_tasks AS (
  WITH tasks_with_readable_names AS (
    SELECT
      id,
      INTERNAL_HUMAN_READABLE_NAVIGATION_TASK_NAME(task_name) as readable_name,
      IFNULL(INTERNAL_EXTRACT_FRAME_TYPE(id), 'unknown frame type') as frame_type
    FROM
      scheduler_tasks_with_mojo
  )
  SELECT
    id,
    printf("%s (%s)", readable_name, frame_type) as task_name,
    'navigation_task' AS task_type
  FROM tasks_with_readable_names
  WHERE readable_name IS NOT NULL
),
-- Add scheduler and mojo full names to non-embedded slices from
-- the "toplevel" category, with mojo ones taking precedence.
non_embedded_toplevel_slices_with_task_name AS (
  SELECT
    task.id AS id,
    COALESCE(
        navigation.task_name,
        java_views.task_name,
        mojo.task_name,
        scheduler.task_name,
        task.name
    ) AS name,
    COALESCE(
        navigation.task_type,
        java_views.task_type,
        mojo.task_type,
        scheduler.task_type,
        "other"
    ) AS task_type,
    COALESCE(
      mojo.post_task_slice_id,
      scheduler.post_task_slice_id)
    as post_task_slice_id,
    COALESCE(
      mojo.scheduling_delay,
      scheduler.scheduling_delay
    ) as scheduling_delay
  FROM non_embedded_toplevel_slices task
  LEFT JOIN scheduler_tasks_with_mojo mojo ON mojo.id = task.id
  LEFT JOIN scheduler_tasks scheduler ON scheduler.id = task.id
  LEFT JOIN java_views_tasks java_views ON java_views.id = task.id
  LEFT JOIN navigation_tasks navigation ON navigation.id = task.id
)
-- Merge slices from toplevel and Java categories.
SELECT * FROM non_embedded_toplevel_slices_with_task_name
UNION
SELECT * FROM non_embedded_java_slices;

CREATE INDEX internal_chrome_tasks_step1_idx ON internal_chrome_tasks_step1(id);

-- For a given slice, find the Chrome task which encloses it.
SELECT CREATE_FUNCTION(
  'INTERNAL_GET_ENCLOSING_CHROME_TASK(slice_id INT)',
  'INT',
  '
    SELECT
      IIF(
        (
          SELECT count()
          FROM internal_chrome_tasks_step1 s1
          WHERE s1.id = $slice_id) != 0,
        $slice_id,
        (
        SELECT
          s2.id
        FROM ancestor_slice($slice_id) s1
        JOIN internal_chrome_tasks_step1 s2 on s1.id = s2.id
      ))
  '
);
SELECT EXPERIMENTAL_MEMOIZE('INTERNAL_GET_ENCLOSING_CHROME_TASK');

-- Same as internal_chrome_tasks_step1, but with adding resolved parent task ids.
CREATE TABLE internal_chrome_tasks AS
SELECT
  id,
  name,
  task_type,
  INTERNAL_GET_ENCLOSING_CHROME_TASK(post_task_slice_id) as parent_task_id,
  scheduling_delay
FROM internal_chrome_tasks_step1;

CREATE INDEX internal_chrome_tasks_idx ON internal_chrome_tasks(id);
CREATE INDEX internal_chrome_tasks_parent_task_idx ON internal_chrome_tasks(parent_task_id);

-- A list of "Chrome tasks": top-level execution units (e.g. scheduler tasks /
-- IPCs / system callbacks) run by Chrome. For a given thread, the slices
-- corresponding to these tasks will not intersect.
--
-- @column id INT              Id for the given task, also the id of the slice this task corresponds to.
-- @column name STRING         Name for the given task.
-- @column task_type STRING    Type of the task (e.g. "scheduler").
-- @column thread_name STRING  Thread name.
-- @column utid INT            Utid.
-- @column process_name STRING Process name.
-- @column upid INT            Upid.
-- @column full_name STRING    Legacy alias for |task_name|.
-- @column ts INT              Alias of |slice.ts|.
-- @column dur INT             Alias of |slice.dur|.
-- @column track_id INT        Alias of |slice.track_id|.
-- @column category STRING     Alias of |slice.category|.
-- @column arg_set_id INT      Alias of |slice.arg_set_id|.
-- @column thread_ts INT       Alias of |slice.thread_ts|.
-- @column thread_dur INT      Alias of |slice.thread_dur|.
-- @column full_name STRING    Legacy alias for |name|.
CREATE VIEW chrome_tasks AS
SELECT
  task.id,
  task.name,
  task_type,
  task.parent_task_id as parent_task_id,
  thread.name AS thread_name,
  thread.tid,
  thread.utid,
  process.name AS process_name,
  process.pid,
  process.upid,
  slice.ts,
  slice.dur,
  slice.track_id,
  slice.category,
  slice.arg_set_id,
  slice.thread_ts,
  slice.thread_dur,
  task.name as full_name
FROM internal_chrome_tasks task
JOIN slice ON task.id = slice.id
JOIN thread_track tt ON slice.track_id = tt.id
JOIN thread USING (utid)
JOIN process USING (upid);

-- Returns a chain of parent chrome tasks for a given slice (i.e.
-- task enclosing the given slice, task which posted the aforementioned task, etc).
--
-- @arg slice_id INT  Id of a slice to trace the chain from (which may or may not be a Chrome task).
-- @column id    INT  Id of the Chrome task.
-- @column depth INT
-- Distance from this task to the original slice: 0 if the task includes the |slice_id|
-- slice, 1 if the task posted the task which includes |slice_id|, etc.
SELECT CREATE_VIEW_FUNCTION('CHROME_ANCESTOR_TASKS(slice_id INT)',
  'id INT, depth INT',
  'WITH RECURSIVE parent_tasks(id, parent_task_id, depth) AS (
    SELECT id, parent_task_id, 0 as depth
    FROM chrome_tasks
    WHERE id = INTERNAL_GET_ENCLOSING_CHROME_TASK($slice_id)
    UNION ALL
    SELECT t.id, t.parent_task_id, pt.depth + 1 as depth
    FROM chrome_tasks t
    INNER JOIN parent_tasks pt
      ON t.id = pt.parent_task_id
  )
  SELECT id, depth
  FROM parent_tasks;'
);

-- Returns the root (i.e. task which doesn't have a parent), which (maybe though a chain of intermediate tasks)
-- has created this task.
--
-- @arg slice_id INT  Id of a slice to trace the root from (which may or may not be a Chrome task).
-- @ret          INT  Id of the root task.
SELECT CREATE_FUNCTION('CHROME_ROOT_TASK_ID(slice_id INT)', 'INT',
  '
    SELECT IIF(parent_task_id is NULL, id, CHROME_ROOT_TASK_ID(parent_task_id))
    FROM chrome_tasks where id = INTERNAL_GET_ENCLOSING_CHROME_TASK($slice_id)
  ');
SELECT EXPERIMENTAL_MEMOIZE('CHROME_ROOT_TASK_ID');

-- Returns the number of descendant Chrome tasks for a given task.
-- @arg task_id INT Chrome task id.
-- @ret         INT Number of descendant tasks.
SELECT CREATE_FUNCTION('CHROME_DESCENDANT_TASK_COUNT(task_id INT)', 'INT',
 '
  SELECT 1 + ifnull((
    select sum(CHROME_DESCENDANT_TASK_COUNT(s1.id))
    FROM chrome_tasks s1 WHERE s1.parent_task_id = $task_id
  ), 0)
 ');
SELECT EXPERIMENTAL_MEMOIZE('CHROME_DESCENDANT_TASK_COUNT');

-- Returns the total duration of descendant Chrome tasks for a given task.
-- @arg task_id INT Chrome task id.
-- @ret         INT Number of descendant tasks.
SELECT CREATE_FUNCTION('CHROME_DESCENDANT_TASK_DUR(task_id INT)', 'INT',
 '
  SELECT max(s1.dur, 0) + ifnull((
    select sum(CHROME_DESCENDANT_TASK_DUR(s2.id))
    FROM chrome_tasks s2 WHERE s2.parent_task_id = $task_id
  ), 0)
  FROM chrome_tasks s1
  WHERE s1.id = $task_id 
 ');
SELECT EXPERIMENTAL_MEMOIZE('CHROME_DESCENDANT_TASK_DUR');
