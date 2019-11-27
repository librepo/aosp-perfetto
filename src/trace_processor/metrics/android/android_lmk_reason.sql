--
-- Copyright 2019 The Android Open Source Project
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

SELECT RUN_METRIC('android/android_lmk.sql');

CREATE VIEW android_lmk_reason_output AS
WITH
lmk_ooms AS (
  SELECT
  l.ts,
  oom_score_val oom
  FROM lmk_events l
  LEFT JOIN oom_score_span o USING (upid)
  WHERE o.ts <= l.ts AND (o.ts + o.dur) > l.ts
)
SELECT AndroidLmkReasonMetric(
  'lmks', (
    SELECT RepeatedField(AndroidLmkReasonMetric_Lmk(
      'oom_score_adj', lo.oom
    ))
    FROM lmk_events l
    JOIN lmk_ooms lo USING (ts)
    ORDER BY l.ts
  )
);
