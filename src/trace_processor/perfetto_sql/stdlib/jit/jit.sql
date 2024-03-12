-- Represents a jitted code snippet
CREATE PERFETTO VIEW jit_code (
  -- Id
  jit_code_id INT,
  -- Time this code was created / allocated
  create_ts INT,
  -- Time this code was destroyed / deallocated. This is a upper bound, as we
  -- can only detect deletions indirectly when new code is allocated overlapping
  -- existing one.
  estimated_delete_ts INT,
  -- Thread that generated the code
  utid INT,
  -- Start address for the generated code
  start_address INT,
  -- Size in bytes of the generated code
  size INT,
  -- Function name
  function_name STRING,
  -- Jitted code (binary data)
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
FROM internal_jit_code;

-- Represents a jitted frame
CREATE PERFETTO VIEW jit_frame (
  -- Jitted code snipped the frame is in
  jit_code_id INT,
  -- Jitted frame
  frame_id INT,
  -- Address of the frame relative to the start of the function 
  func_rel_pc INT
) AS
SELECT
  ijf.jit_code_id,
  ijf.frame_id,
  spf.rel_pc - (jc.start_address - spm.start) AS func_rel_pc
FROM
  internal_jit_frame AS ijf,
  jit_code AS jc
USING (jit_code_id),
stack_profile_frame AS spf
ON ijf.frame_id = spf.id,
stack_profile_mapping AS spm
ON spf.mapping = spm.id;
