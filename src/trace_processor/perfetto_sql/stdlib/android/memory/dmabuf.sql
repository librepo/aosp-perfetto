CREATE PERFETTO TABLE _raw_dmabuf_events AS
SELECT
  (
    SELECT
      int_value
    FROM args
    WHERE
      arg_set_id = c.arg_set_id AND key = 'inode'
  ) AS inode,
  tt.utid,
  c.ts,
  cast_int!(c.value) AS buf_size
FROM thread_counter_track AS tt
JOIN counter AS c
  ON c.track_id = tt.id
WHERE
  tt.name = 'mem.dma_heap_change';

CREATE PERFETTO TABLE _gralloc_binders AS
WITH
  gralloc_threads AS (
    SELECT
      utid
    FROM process
    JOIN thread
      USING (upid)
    WHERE
      process.name GLOB '/vendor/bin/hw/android.hardware.graphics.allocator*'
  )
SELECT
  flow.slice_out AS client_slice_id,
  gralloc_slice.ts,
  gralloc_slice.dur,
  thread_track.utid
FROM slice AS gralloc_slice
JOIN thread_track
  ON gralloc_slice.track_id = thread_track.id
JOIN gralloc_threads
  USING (utid)
JOIN flow
  ON gralloc_slice.id = flow.slice_in
WHERE
  gralloc_slice.name = 'binder reply';

CREATE PERFETTO TABLE _attributed_dmabufs AS
SELECT
  r.inode,
  r.ts,
  r.buf_size,
  coalesce(client_thread.utid, r.utid) AS attr_utid
FROM _raw_dmabuf_events AS r
LEFT JOIN _gralloc_binders AS gb
  ON r.utid = gb.utid AND r.ts BETWEEN gb.ts AND gb.ts + gb.dur
LEFT JOIN thread_track AS client_thread
  ON gb.client_slice_id = client_thread.id
ORDER BY
  r.inode,
  r.ts;

CREATE PERFETTO FUNCTION _alloc_source(
    is_alloc BOOL,
    inode LONG,
    ts TIMESTAMP
)
RETURNS LONG AS
SELECT
  attr_utid
FROM _attributed_dmabufs
WHERE
  inode = $inode
  AND (
    (
      $is_alloc AND ts = $ts
    ) OR (
      NOT $is_alloc AND ts < $ts
    )
  )
ORDER BY
  ts DESC
LIMIT 1;

CREATE PERFETTO TABLE android_dmabuf_allocs (
  -- timestamp of the allocation
  ts TIMESTAMP,
  -- allocation size (will be negative for release)
  buf_size LONG,
  -- dmabuf inode
  inode LONG,
  -- utid of thread responsible for the allocation
  -- if a dmabuf is allocated by gralloc we follow the binder transaction
  -- to the requesting thread (requires binder tracing)
  utid JOINID(thread.id),
  -- tid of thread responsible for the allocation
  tid LONG,
  -- thread name
  thread_name STRING,
  -- upid of process responsible for the allocation (matches utid)
  upid JOINID(process.id),
  -- pid of process responsible for the allocation
  pid LONG,
  -- process name
  process_name STRING
) AS
WITH
  _thread_allocs AS (
    SELECT
      inode,
      ts,
      buf_size,
      _alloc_source(buf_size > 0, inode, ts) AS utid
    FROM _attributed_dmabufs
  )
SELECT
  ts,
  buf_size,
  inode,
  utid,
  tid,
  thread.name AS thread_name,
  upid,
  pid,
  process.name AS process_name
FROM _thread_allocs AS allocs
JOIN thread
  USING (utid)
LEFT JOIN process
  USING (upid)
ORDER BY
  ts;
