INCLUDE PERFETTO MODULE slices.with_context;

CREATE PERFETTO FUNCTION _get_process_id_for_surfaceflinger()
-- The process id for surfaceflinger.
RETURNS LONG AS
SELECT
  upid
FROM process
WHERE
  name GLOB '*surfaceflinger*'
LIMIT 1;

CREATE PERFETTO TABLE _process_type_to_name (
  -- The process type: one of 'Browser' or 'GPU'.
  process_type STRING,
  -- The process name for Chrome traces.
  process_name STRING,
  -- Substring identifying the process for system traces.
  process_glob STRING
) AS
WITH
  process_names(process_type, process_name, process_glob) AS (
    VALUES
      ('Browser', 'Browser', '*.chrome'),
      ('GPU', 'Gpu', '*.chrome*:privileged_process*')
  )
SELECT
  process_type,
  process_name,
  process_glob
FROM process_names;

CREATE PERFETTO FUNCTION _get_process_name(
    -- The process type: one of 'Browser' or 'GPU'.
    type STRING
)
-- The process name
RETURNS STRING AS
SELECT
  process_name
FROM _process_type_to_name
WHERE
  process_type = $type
LIMIT 1;

CREATE PERFETTO FUNCTION _get_process_glob(
    -- The process type: one of 'Browser' or 'GPU'.
    type STRING
)
-- A substring of the process name that can be used in GLOB calculations.
RETURNS STRING AS
SELECT
  process_glob
FROM _process_type_to_name
WHERE
  process_type = $type
LIMIT 1;

CREATE PERFETTO FUNCTION _get_process_id_by_type(
    -- The process type: one of 'Browser' or 'GPU'.
    type STRING
)
RETURNS TABLE (
  -- The process id for the process type.
  upid JOINID(process.id)
) AS
SELECT
  upid
FROM process
WHERE
  name = _get_process_name($type) OR name GLOB _get_process_glob($type);

CREATE PERFETTO FUNCTION _get_renderer_upid_for_event_latency(
    -- The slice id for an EventLatency slice.
    id LONG
)
-- The process id for an EventLatency slice. This is the Renderer process.
RETURNS LONG AS
SELECT
  upid
FROM process_slice
WHERE
  id = $id;

CREATE PERFETTO FUNCTION _processes_by_type_for_event_latency(
    -- The process type that the thread is on: one of 'Browser', 'Renderer' or
    -- 'GPU'.
    type STRING,
    -- The name of the thread.
    thread STRING,
    -- The slice id of an EventLatency slice.
    event_latency_id LONG
)
RETURNS TABLE (
  upid JOINID(process.id)
) AS
WITH
  all_upids AS (
    -- Renderer process upids
    SELECT
      $type AS process,
      $thread AS thread,
      $event_latency_id AS event_latency_id,
      _get_renderer_upid_for_event_latency($event_latency_id) AS upid
    WHERE
      $type = 'Renderer'
    UNION ALL
    -- surfaceflinger upids
    SELECT
      $type AS process,
      $thread AS thread,
      $event_latency_id AS event_latency_id,
      _get_process_id_for_surfaceflinger() AS upid
    WHERE
      $type = 'GPU' AND $thread = 'surfaceflinger'
    UNION ALL
    -- Generic Browser and GPU process upids
    SELECT
      $type AS process,
      $thread AS thread,
      $event_latency_id AS event_latency_id,
      upid
    FROM _get_process_id_by_type($type)
    WHERE
      $type = 'Browser' OR (
        $type = 'GPU' AND $thread != 'surfaceflinger'
      )
  )
SELECT
  upid
FROM all_upids;

CREATE PERFETTO FUNCTION chrome_select_scroll_jank_cause_thread(
    -- The slice id of an EventLatency slice.
    event_latency_id LONG,
    -- The process type that the thread is on: one of 'Browser', 'Renderer' or
    -- 'GPU'.
    process_type STRING,
    -- The name of the thread.
    thread_name STRING
)
RETURNS TABLE (
  -- The utid associated with |thread| on the process with |upid|.
  utid JOINID(thread.id)
) AS
WITH
  threads AS (
    SELECT
      utid
    FROM thread
    WHERE
      upid IN (
        SELECT DISTINCT
          upid
        FROM _processes_by_type_for_event_latency($process_type, $thread_name, $event_latency_id)
      )
      AND name = $thread_name
  )
SELECT DISTINCT
  utid
FROM thread_slice
WHERE
  utid IN (
    SELECT
      utid
    FROM threads
  )
  AND ts >= (
    SELECT
      ts
    FROM slice
    WHERE
      id = $event_latency_id
    LIMIT 1
  )
  AND ts <= (
    SELECT
      ts + dur
    FROM slice
    WHERE
      id = $event_latency_id
    LIMIT 1
  );
