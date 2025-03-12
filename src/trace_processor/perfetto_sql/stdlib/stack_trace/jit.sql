CREATE PERFETTO VIEW _jit_code (
  -- Unique jit code id.
  jit_code_id LONG,
  -- Time this code was created / allocated.
  create_ts TIMESTAMP,
  -- Time this code was destroyed / deallocated. This is a upper bound, as we
  -- can only detect deletions indirectly when new code is allocated overlapping
  -- existing one.
  estimated_delete_ts TIMESTAMP,
  -- Thread that generated the code.
  utid JOINID(thread.id),
  -- Start address for the generated code.
  start_address LONG,
  -- Size in bytes of the generated code.
  size LONG,
  -- Function name.
  function_name STRING,
  -- Jitted code (binary data).
  native_code BYTES
) AS
SELECT
  id AS jit_code_id,
  create_ts,
  estimated_delete_ts,
  utid,
  start_address,
  size,
  function_name,
  base64_decode(native_code_base64) AS native_code
FROM __intrinsic_jit_code;

CREATE PERFETTO VIEW _jit_frame (
  -- Jitted code snipped the frame is in (joins with _jit_code.jit_code_id).
  jit_code_id LONG,
  -- Jitted frame (joins with stack_profile_frame.id).
  frame_id LONG
) AS
SELECT
  jit_code_id,
  frame_id
FROM __intrinsic_jit_frame;
