
create or replace perfetto table _filtered_deep_idle_offsets as
SELECT cpu, offset_ns
FROM _device_cpu_deep_idle_offsets as offsets, android_device_name as device
WHERE offsets.device = device.name
order by cpu;

-- Adjust duration of active portion to be slightly longer to account for
-- overhead cost of transitioning out of deep idle. This is done because the
-- device is active and consumes power for longer than the logs actually report.
CREATE or replace PERFETTO TABLE _adjusted_deep_idle AS
WITH
  idle_prev AS (
    SELECT
      ts,
      dur,
      idle,
      lag(idle) OVER (PARTITION BY track_id ORDER BY ts) AS idle_prev,
      cpu
    FROM cpu_idle_counters
  ),
  -- Adjusted ts if applicable, which makes the current deep idle state
  -- slightly shorter.
  idle_mod AS (
    SELECT
      IIF(
        idle_prev = -1 AND idle = 1,
        IIF(dur > offset_ns, ts + offset_ns, ts + dur),
        ts
      ) as ts,
      -- ts_next is the starting timestamp of the next slice (e.g. end ts of
      -- current slice)
      ts + dur as ts_next,
      cpu,
      idle
    FROM idle_prev
    join _filtered_deep_idle_offsets using (cpu)
  )
SELECT
  ts,
  lead(ts, 1, trace_end()) OVER (PARTITION BY cpu ORDER by ts) - ts as dur,
cpu,
  idle
FROM idle_mod
WHERE ts != ts_next;

drop table if exists idle_freq;
create virtual table idle_freq using span_join(cpu_freq_counters partitioned cpu, _adjusted_deep_idle partitioned cpu);

create or replace perfetto table _idle_freq_materialized as
select * From idle_freq;

CREATE or replace perfetto TABLE _filtered_curves_1d_raw AS
SELECT cp.cpu, freq_khz, active, idle0, idle1
FROM _device_curves_1d as dc
JOIN android_device_name as device ON dc.device = device.name
JOIN _cpu_to_policy_map as cp ON dc.policy = cp.policy and dc.device = cp.device;

drop table if exists _filtered_curves_1d;
CREATE TABLE _filtered_curves_1d AS
SELECT cpu, freq_khz, -1 as idle, active as curve_value
FROM _filtered_curves_1d_raw
union all
SELECT cpu, freq_khz, 0, idle0
FROM _filtered_curves_1d_raw
union all
SELECT cpu, freq_khz, 1, idle1
FROM _filtered_curves_1d_raw;

drop index if exists policy_freq;
CREATE INDEX policy_freq ON _filtered_curves_1d(cpu, freq_khz, idle);


CREATE OR REPLACE PERFETTO TABLE _other_cpu_independent
AS
SELECT if.*, pol.curve_value
FROM _idle_freq_materialized if
join _filtered_curves_1d pol on if.cpu = pol.cpu and if.idle = pol.idle and if.freq = pol.freq_khz;