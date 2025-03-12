INCLUDE PERFETTO MODULE android.startup.startup_events;

CREATE PERFETTO VIEW _activity_intent_received AS
SELECT
  ts
FROM slice
WHERE
  name = 'MetricsLogger:launchObserverNotifyIntentStarted';

CREATE PERFETTO TABLE _activity_intent_recv_spans AS
SELECT
  ts,
  lead(ts, 1, trace_end()) OVER (ORDER BY ts) - ts AS dur
FROM _activity_intent_received
ORDER BY
  ts;

CREATE PERFETTO VIEW _startup_partitions AS
SELECT
  *
FROM _activity_intent_recv_spans AS spans
WHERE
  1 = (
    SELECT
      count(1)
    FROM _startup_events
    WHERE
      _startup_events.ts BETWEEN spans.ts AND spans.ts + spans.dur
  );

CREATE PERFETTO VIEW _activity_intent_startup_successful AS
SELECT
  ts
FROM slice
WHERE
  name = 'MetricsLogger:launchObserverNotifyActivityLaunchFinished';

CREATE PERFETTO TABLE _startups_minsdk29 AS
SELECT
  lpart.ts,
  le.ts_end,
  le.ts_end - lpart.ts AS dur,
  package_name AS package,
  NULL AS startup_type
FROM _startup_partitions AS lpart
JOIN _startup_events AS le
  ON (
    le.ts BETWEEN lpart.ts AND lpart.ts + lpart.dur
  )
  AND (
    le.ts_end BETWEEN lpart.ts AND lpart.ts + lpart.dur
  )
WHERE
  (
    SELECT
      count(1)
    FROM _activity_intent_startup_successful AS successful
    WHERE
      successful.ts BETWEEN lpart.ts AND lpart.ts + lpart.dur
  ) > 0
ORDER BY
  lpart.ts;
