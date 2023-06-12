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

-- SurfaceFlinger's Layers and properties.
--
-- @column ts                  Timestamp.
-- @column snapshot_id         Layers snapshot id.
-- @column layer_id            Layer id (from SurfaceFlinger trace).
-- @column layer_name          Layer name.
-- @column key                 Layer's property key.
-- @column value               Layer's property value.
-- @column value_type          Layer's property type.
CREATE VIEW sf_layer AS
SELECT
    sfs.ts,
    sfl.snapshot_id,
    EXTRACT_ARG(sfl.arg_set_id, 'id') as layer_id,
    EXTRACT_ARG(sfl.arg_set_id, 'name') as layer_name,
    args.key as key,
    args.display_value as value,
    args.value_type
FROM
    surfaceflinger_layer as sfl
    INNER JOIN surfaceflinger_layers_snapshot as sfs ON sfl.snapshot_id = sfs.id
    INNER JOIN args ON sfl.arg_set_id = args.arg_set_id
ORDER BY snapshot_id;

-- SurfaceFlinger's Transactions and properties.
--
-- @column ts                  Timestamp.
-- @column trace_entry_id      Trace entry id.
-- @column key                 Trace entry's property key.
-- @column value               Trace entry's property value.
-- @column value_type          Trace entry's property type.
CREATE VIEW sf_transaction AS
SELECT
    sft.ts,
    sft.id AS trace_entry_id,
    args.key,
    args.display_value AS value,
    args.value_type
FROM
    surfaceflinger_transactions AS sft
    INNER JOIN args ON sft.arg_set_id = args.arg_set_id
ORDER BY trace_entry_id;
