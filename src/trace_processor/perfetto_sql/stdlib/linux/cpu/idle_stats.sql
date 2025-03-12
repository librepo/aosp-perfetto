INCLUDE PERFETTO MODULE linux.cpu.idle;

CREATE PERFETTO TABLE cpu_idle_stats (
  -- CPU core number.
  cpu LONG,
  -- CPU idle state (C-states).
  state LONG,
  -- The count of entering idle state.
  count LONG,
  -- Total CPU core idle state duration.
  dur DURATION,
  -- Average CPU core idle state duration.
  avg_dur DURATION,
  -- Idle state percentage of non suspend time (C-states + P-states).
  idle_percent DOUBLE
) AS
WITH
  grouped AS (
    SELECT
      cpu,
      (
        idle + 1
      ) AS state,
      count(idle) AS count,
      sum(dur) AS dur,
      sum(dur) / count(idle) AS avg_dur
    FROM cpu_idle_counters AS c
    WHERE
      c.idle >= 0
    GROUP BY
      c.cpu,
      c.idle
  ),
  total AS (
    SELECT
      cpu,
      sum(dur) AS dur
    FROM cpu_idle_counters
    GROUP BY
      cpu
  )
SELECT
  g.*,
  g.dur * 100.0 / t.dur AS idle_percent
FROM grouped AS g
JOIN total AS t
  USING (cpu);
