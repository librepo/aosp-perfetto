CREATE PERFETTO VIEW android_windowmanager (
  -- Snapshot id
  id LONG,
  -- Timestamp when the snapshot was triggered
  ts TIMESTAMP,
  -- Extra args parsed from the proto message
  arg_set_id ARGSETID
) AS
SELECT
  id,
  ts,
  arg_set_id
FROM __intrinsic_windowmanager;
