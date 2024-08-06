INCLUDE PERFETTO MODULE linux.cpu.idle;
INCLUDE PERFETTO MODULE intervals.intersect;
INCLUDE PERFETTO MODULE wattson.curves.grouped;                                                       
INCLUDE PERFETTO MODULE viz.summary.threads_w_processes;                                              

                                                        
                                                                                                      
DROP TABLE IF EXISTS _threads_w_idle_state;                                                  
CREATE VIRTUAL TABLE _threads_w_idle_state                                             
USING                                                                                                 
  SPAN_JOIN(                                                                                          
    cpu_idle_counters partitioned cpu,                                                        
    -- _adjusted_deep_idle partitioned cpu,   
    _sched_w_thread_process_package_summary partitioned cpu                                           
  );                                                                                                  
                                          
CREATE OR REPLACE PERFETTO TABLE _test AS
WITH _filtered_data AS (
  SELECT
    ts,
    dur,
    cpu,
    idle,
    utid,
    LAG(thread_name, 1) OVER (PARTITION BY cpu ORDER BY ts) as prev_thread_name,
    thread_name,
    LEAD(thread_name, 1) OVER (PARTITION BY cpu ORDER BY ts) as next_thread_name,
    -- Need utid from before and idle from after because current slice (ts, dur pair)
    -- represents the duration that is accounts for wakeup cost and needs to be
    -- attributed to the thread before
    LAG(utid, 1) OVER (PARTITION BY cpu ORDER BY ts) as prev_utid,
    LEAD(idle, 1) OVER (PARTITION BY cpu ORDER BY ts) as next_idle
  FROM _threads_w_idle_state
)
SELECT
  *
FROM _filtered_data
WHERE true
-- AND ts > 192270695574933
AND ts > 192270193199673 AND ts < 192270243951705
--AND idle = -1 AND next_idle = 1
;


CREATE OR REPLACE PERFETTO TABLE _deep_idle_cpus AS
SELECT cpu
FROM _wattson_device as d
JOIN _device_cpu_deep_idle_offsets as map ON map.device = d.name
WHERE offset_ns > 0;

DROP TABLE IF EXISTS _unioned_windowed_wattson;
CREATE PERFETTO TABLE _unioned_windowed_wattson AS
  SELECT ts, dur, 0 as cpu, cpu0_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 0 = cpu)
  UNION ALL
  SELECT ts, dur, 1 as cpu, cpu1_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 1 = cpu)
  UNION ALL
  SELECT ts, dur, 2 as cpu, cpu2_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 2 = cpu)
  UNION ALL
  SELECT ts, dur, 3 as cpu, cpu3_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 3 = cpu)
  UNION ALL
  SELECT ts, dur, 4 as cpu, cpu4_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 4 = cpu)
  UNION ALL
  SELECT ts, dur, 5 as cpu, cpu5_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 5 = cpu)
  UNION ALL
  SELECT ts, dur, 6 as cpu, cpu6_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 6 = cpu)
  UNION ALL
  SELECT ts, dur, 7 as cpu, cpu7_mw as estimate_mw
  FROM _system_state_mw
  WHERE EXISTS (SELECT cpu FROM _deep_idle_cpus WHERE 7 = cpu);

CREATE OR REPLACE PERFETTO MACRO _ii_table(tab TableOrSubquery)
RETURNS TableOrSubquery AS (SELECT _auto_id AS id, * FROM $tab);

CREATE OR REPLACE PERFETTO TABLE _test0 AS
SELECT
  ii.ts,
  ii.dur,
  c.estimate_mw,
  b.prev_thread_name,
  b.prev_utid
FROM _interval_intersect!(
  (
    _ii_table!(_adjusted_deep_idle),
    _ii_table!(_test),
    _ii_table!(_unioned_windowed_wattson)
  ),
  (cpu)
) ii
JOIN _test as b ON b._auto_id = id_1
JOIN _unioned_windowed_wattson as c ON c._auto_id = id_2
;



select * from _test
