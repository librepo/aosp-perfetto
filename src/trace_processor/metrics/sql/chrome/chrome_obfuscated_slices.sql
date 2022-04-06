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


SELECT RUN_METRIC('chrome/chrome_obfuscated_slices_for_prefix.sql', 'table_name', 'looper_dispatch', 'prefix', 'Looper.Dispatch: ');
SELECT RUN_METRIC('chrome/chrome_obfuscated_slices_for_prefix.sql', 'table_name', 'async_task_run', 'prefix', 'AsyncTask.run: ');
SELECT RUN_METRIC('chrome/chrome_obfuscated_slices_for_prefix.sql', 'table_name', 'chained_task_run', 'prefix', 'ChainedTask.run: ');
SELECT RUN_METRIC('chrome/chrome_obfuscated_slices_for_prefix.sql', 'table_name', 'jni_post_task', 'prefix', 'JniPostTask: ');

DROP VIEW IF EXISTS chrome_joined_obfuscated_slices;

CREATE VIEW chrome_joined_obfuscated_slices AS
SELECT * FROM chrome_looper_dispatch_obfuscated_slices
  UNION ALL
SELECT * FROM chrome_async_task_run_obfuscated_slices
  UNION ALL
SELECT * FROM chrome_chained_task_run_obfuscated_slices
  UNION ALL
SELECT * FROM chrome_jni_post_task_obfuscated_slices;

DROP VIEW IF EXISTS chrome_obfuscated_slices_output;

CREATE VIEW chrome_obfuscated_slices_output AS
SELECT ChromeObfuscatedSlices(
  'chrome_version_code', (
    SELECT RepeatedField(int_value)
    FROM metadata
    WHERE name = 'cr-playstore_version_code'
    ORDER BY int_value
  ),
  'slice', (
    SELECT RepeatedField(ChromeObfuscatedSlice('full_name', full_name, 'obfuscated_name', obfuscated_name))
    FROM chrome_joined_obfuscated_slices
    ORDER BY full_name
  )
);
