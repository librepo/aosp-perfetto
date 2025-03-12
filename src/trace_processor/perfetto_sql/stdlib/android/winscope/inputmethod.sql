CREATE PERFETTO VIEW android_inputmethod_clients (
  -- Dump id
  id LONG,
  -- Timestamp when the dump was triggered
  ts TIMESTAMP,
  -- Extra args parsed from the proto message
  arg_set_id ARGSETID
) AS
SELECT
  id,
  ts,
  arg_set_id
FROM __intrinsic_inputmethod_clients;

CREATE PERFETTO VIEW android_inputmethod_manager_service (
  -- Dump id
  id LONG,
  -- Timestamp when the dump was triggered
  ts TIMESTAMP,
  -- Extra args parsed from the proto message
  arg_set_id ARGSETID
) AS
SELECT
  id,
  ts,
  arg_set_id
FROM __intrinsic_inputmethod_manager_service;

CREATE PERFETTO VIEW android_inputmethod_service (
  -- Dump id
  id LONG,
  -- Timestamp when the dump was triggered
  ts TIMESTAMP,
  -- Extra args parsed from the proto message
  arg_set_id ARGSETID
) AS
SELECT
  id,
  ts,
  arg_set_id
FROM __intrinsic_inputmethod_service;
