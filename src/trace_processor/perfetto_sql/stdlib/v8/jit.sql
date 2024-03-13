--
-- Copyright 2024 The Android Open Source Project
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


-- Represents one V8 Isolate instance
CREATE PERFETTO VIEW v8_isolate(
  -- Id
  v8_isolate_id UINT,
  -- Process the isolate was created in
  upid UINT,
  -- Internal id used by the v8 engine. Unique in a process
  internal_isolate_id UINT,
  -- Absolute start address of the embedded code blob
  embedded_blob_code_start_address LONG,
  -- Size in bytes of the embedded code blob
  embedded_blob_code_size LONG,
  -- If this Isolate defines a CodeRange its base address is stored here
  code_range_base_address LONG,
  -- If this Isolate defines a CodeRange its size is stored here
  code_range_size LONG,
  -- Whether the code range for this Isolate is shared with others in the same
  -- process. There is at max one such shared code range per process
  shared_code_range LONG,
  -- Used when short builtin calls are enabled, where embedded builtins are
  -- copied into the CodeRange so calls can be nearer.
  embedded_blob_code_copy_start_address LONG
) AS
SELECT
  id AS v8_isolate_id,
  upid,
  internal_isolate_id,
  embedded_blob_code_start_address,
  embedded_blob_code_size,
  code_range_base_address,
  code_range_size,
  shared_code_range,
  embedded_blob_code_copy_start_address
FROM
  __intrinsic_v8_isolate;


-- Represents one Javascript script
CREATE PERFETTO VIEW v8_js_script (
  -- Id
  v8_js_script_id UINT,
  -- V8 isolate
  v8_isolate_id UINT,
  -- Script id used by the V8 engine
  internal_script_id UINT, 
  -- Script type
  script_type STRING,
  -- Script name
  name STRING,
  -- Actual contents of the script
  source STRING
) AS
SELECT
  id AS v8_js_script_id,
  v8_isolate_id,
  internal_script_id,
  script_type,
  name,
  source
FROM
  __intrinsic_v8_js_script;


-- Represents one WASM script
CREATE PERFETTO VIEW v8_wasm_script (
  -- Id
  v8_wasm_script_id UINT,
  -- V8 Isolate
  v8_isolate_id UINT,
  -- Script id used by the V8 engine
  internal_script_id UINT,
  -- URL of the source
  url STRING,
  -- Actual contents of the script
  source STRING
) AS
SELECT 
  id AS v8_wasm_script_id,
  v8_isolate_id,
  internal_script_id,
  url,
  source
FROM
  __intrinsic_v8_wasm_script; 


-- Represents a v8 Javascript function
CREATE PERFETTO VIEW v8_js_function (
  -- Id
  v8_js_function_id UINT,
  -- Function name
  name STRING,
  -- Script where the function is defined
  v8_js_script_id UINT,
  -- Whether this function represents the top level script
  is_toplevel BOOL,
  -- Function kind (e.g. regular function or constructor)
  kind STRING,
  -- Line in script where function is defined. Starts at 1
  line UINT,
  -- Column in script where function is defined. Starts at 1
  col UINT
) AS
SELECT
  id AS v8_js_function_id,
  name,
  v8_js_script_id,
  is_toplevel,
  kind,
  line,
  col
FROM
  __intrinsic_v8_js_function;
