--
-- Copyright 2022 The Android Open Source Project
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

-- Create |chrome_tasks| table, which contains a subset of thread_slice
-- table of the slices which should be considered top-level Chrome tasks with the
-- additional |full_name| column, derived from subevents.
DROP TABLE IF EXISTS chrome_tasks_internal;
CREATE TABLE chrome_tasks_internal AS
WITH
  -- Select slices from "toplevel" category which do not have another
  -- "toplevel" slice as ancestor. The possible cases include sync mojo messages
  -- and tasks in nested runloops.
  non_embedded_toplevel_slices AS (
     SELECT * FROM thread_slice s
     WHERE
       category="toplevel"
       AND (SELECT count() FROM ancestor_slice(s.id) s2 WHERE s2.category="toplevel")=0
     ORDER BY id
  ),
  -- Select slices from "Java" category which do not have another "Java" or
  -- "toplevel" slice as parent. In the longer term they should probably belong
  -- to "toplevel" category as well, but for now this will have to do.
  non_embedded_java_slices AS (
    SELECT name as full_name, "java" as task_type, id 
    FROM thread_slice s
    WHERE
      category="Java"
      AND (SELECT count()
           FROM ancestor_slice(s.id) s2
           WHERE s2.category="toplevel" or s2.category="Java")=0
    ORDER BY id
  ),
  -- Select all new-style (post crrev.com/c/3270337) mojo slices and
  -- generate |full_name| for them.
  -- If extended tracing is enabled, the slice name will have the full method
  -- name (i.e. "Receive content::mojom::FrameHost::DidStopLoading") and we
  -- should use it as a full name.
  -- If extended tracing is not enabled, we should include the interface name
  -- and method hash into the full name.
  new_mojo_slices AS (
    SELECT
      CASE
        WHEN name="Receive mojo message" THEN
          printf("%s message (hash=%d)",
            EXTRACT_ARG(s.arg_set_id, "chrome_mojo_event_info.mojo_interface_tag"),
            EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.ipc_hash"))
        WHEN name="Receive mojo reply" THEN
          printf("%s reply (hash=%d)",
            EXTRACT_ARG(s.arg_set_id, "chrome_mojo_event_info.mojo_interface_tag"),
            EXTRACT_ARG(arg_set_id, "chrome_mojo_event_info.ipc_hash"))
        ELSE name END as full_name,
      "mojo" as task_type,
      s.id
    FROM slice s
    WHERE
      category="toplevel"
      AND name GLOB 'Receive *'
    ORDER BY id
  ),
  -- Select old-style slices for channel-associated mojo events.
  old_associated_mojo_slices AS (
    SELECT
        printf("%s message (hash=%d)",
          s.name,
          (select
            EXTRACT_ARG(s2.arg_set_id, "chrome_mojo_event_info.ipc_hash")
           FROM descendant_slice(s.id) s2
           WHERE s2.name="ScopedSetIpcHash"
           ORDER BY s2.id
           LIMIT 1)) as full_name,
      "mojo" as task_type,
      s.id
    FROM slice s
    WHERE
      category="mojom"
      AND name GLOB '*.mojom.*'
    ORDER BY id
  ),
  -- Select old-style slices for non-(channel-associated) mojo events.
  old_non_associated_mojo_slices AS (
    SELECT
        printf("%s message (hash=%d)",
          EXTRACT_ARG(s.arg_set_id, "chrome_mojo_event_info.mojo_interface_tag"),
          (select
            EXTRACT_ARG(s2.arg_set_id, "chrome_mojo_event_info.ipc_hash")
           FROM descendant_slice(s.id) s2
           WHERE s2.name="ScopedSetIpcHash"
           ORDER BY s2.id
           LIMIT 1)) as full_name,
      "mojo" as task_type,
      s.id
    FROM slice s
    WHERE
      category="toplevel" and name="Connector::DispatchMessage"
    ORDER BY id
  ),
  -- Merge all mojo slices.
  all_mojo_slices_non_sorted AS (
    SELECT * from new_mojo_slices
    UNION
    SELECT * from old_associated_mojo_slices
    UNION
    SELECT * from old_non_associated_mojo_slices
  ),
  -- And sort them.
  all_mojo_slices AS (
    SELECT * from all_mojo_slices_non_sorted
    ORDER BY id
  ),
  -- Select all scheduler tasks and include |posted_from| into the full name.
  scheduler_tasks AS (
    SELECT
      printf("RunTask (posted_from=%s:%s)",
        EXTRACT_ARG(s.arg_set_id, "task.posted_from.file_name"),
        EXTRACT_ARG(s.arg_set_id, "task.posted_from.function_name")) as full_name,
      "scheduler" as task_type,
      s.id
    FROM slice s
    WHERE
      category="toplevel" AND
      (name="ThreadControllerImpl::RunTask" or name="ThreadPool_RunTask")
    ORDER BY id
  ),
  -- Select scheduler tasks which are used to run mojo messages and use the mojo names
  -- as full names for these slices.
  -- We restrict this to specific scheduler tasks which are expected to run mojo
  -- tasks due to sync mojo events, which also emit similar events.
  scheduler_tasks_with_mojo AS (
    SELECT
      (SELECT full_name FROM descendant_slice(s1.id) s2
        JOIN all_mojo_slices s3 ON s2.id = s3.id
        ORDER BY s2.depth LIMIT 1) as full_name,
      "mojo" as task_type,
      s1.id
    FROM
      scheduler_tasks s1
    WHERE
      s1.full_name IN (
        "RunTask (posted_from=mojo/public/cpp/system/simple_watcher.cc:Notify)",
        "RunTask (posted_from=mojo/public/cpp/bindings/lib/connector.cc:PostDispatchNextMessageFromPipe)",
        "RunTask (posted_from=ipc/ipc_mojo_bootstrap.cc:Accept)")
    ORDER BY id
  ),
  -- Add scheduler and mojo full names to non-embedded slices from
  -- the "toplevel" category, with mojo ones taking precedence.
  non_embedded_toplevel_slices_with_full_name AS (
    SELECT
       COALESCE(s2.full_name, s3.full_name, s1.name) AS full_name,
       COALESCE(s2.task_type, s3.task_type, "other") as task_type,
       s1.id as id
    FROM non_embedded_toplevel_slices s1
    LEFT JOIN scheduler_tasks_with_mojo s2 ON s2.id = s1.id
    LEFT JOIN scheduler_tasks s3 ON s3.id = s1.id
    ORDER BY id
  ),
  -- Merge slices from toplevel and Java categories.
  non_sorted_tasks AS (
    SELECT * from non_embedded_toplevel_slices_with_full_name
    UNION ALL
    SELECT * from non_embedded_java_slices
  )
SELECT * FROM non_sorted_tasks
ORDER BY id;

DROP VIEW IF EXISTS chrome_tasks;
CREATE VIEW chrome_tasks AS
SELECT
  full_name,
  task_type,
  thread.name as thread_name,
  thread.utid,
  process.name as process_name,
  thread.upid,
  ts.*
FROM chrome_tasks_internal cti
JOIN thread_slice ts USING (id)
JOIN thread_track tt ON ts.track_id=tt.id
JOIN thread USING (utid)
JOIN process USING (upid);
