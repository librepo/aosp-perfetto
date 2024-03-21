INCLUDE PERFETTO MODULE android.startup.startups;

-- Collect the important timestamps for Multiuser events.
DROP VIEW IF EXISTS auto_multiuser_events;
CREATE PERFETTO VIEW auto_multiuser_events AS
SELECT
  user_start_time_ns AS event_start_time_ns,
  launcher_end_time_ns AS event_end_time_ns
FROM
  (
    SELECT MAX(slice.ts) as user_start_time_ns
    FROM slice
    WHERE (
        slice.name like "UserController.startUser%"
        AND slice.name not like "UserController.startUser-10%"
    )
  ),
  (
    SELECT ts_end AS launcher_end_time_ns
    FROM android_startups
    WHERE (package = 'com.android.car.carlauncher')
  );

DROP VIEW IF EXISTS multiuser_timing;
CREATE PERFETTO VIEW multiuser_timing AS
SELECT
  CAST((event_end_time_ns - event_start_time_ns) / 1e6 + 0.5 AS INT) AS duration_ms
FROM
  auto_multiuser_events
WHERE duration_ms > 0
ORDER BY duration_ms ASC
LIMIT 1;

DROP VIEW IF EXISTS android_auto_multiuser_output;
CREATE PERFETTO VIEW android_auto_multiuser_output AS
SELECT AndroidMultiuserMetric (
    'user_switch', AndroidMultiuserMetric_EventData(
        'duration_ms', (
            SELECT duration_ms FROM multiuser_timing
        )
    )
);