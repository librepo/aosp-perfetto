--
-- Copyright 2020 The Android Open Source Project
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

-- A view with all Chrome processes.
DROP VIEW IF EXISTS chrome_process;
CREATE VIEW chrome_process AS
  SELECT *
  FROM process WHERE (
    -- Chrome package names.
    name like 'com.android.chrome%' or
    name like 'com.chrome.beta%' or
    name like 'com.chrome.dev%' or
    name like 'com.chrome.canary%' or
    name like 'com.google.android.apps.chrome%' or
    name like 'org.chromium.chrome%' or
    -- Chrome process descriptor names.
    name = 'Browser' or
    name = 'Renderer' or
    name = 'Utility' or
    name = 'Zygote' or
    name = 'SandboxHelper' or
    name = 'Gpu' or
    name = 'PpapiPlugin' or
    name = 'PpapiBroker');

-- A view with all Chrome threads.
DROP VIEW IF EXISTS chrome_thread;
CREATE VIEW chrome_thread AS
  SELECT thread.*
  FROM thread, chrome_process
  WHERE thread.upid = chrome_process.upid;
