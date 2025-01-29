DROP VIEW IF EXISTS trusty_tee_cpu_timeline;
CREATE PERFETTO VIEW trusty_tee_cpu_timeline AS
SELECT
     'slice' AS track_type,
     ts,
     dur,
     cpu,
     priority,
     thread.utid AS track_id,
     thread.name AS slice_name,
     'Trusty-NOP Threads' AS group_name
FROM sched
JOIN thread USING (utid)
WHERE slice_name GLOB 'trusty-nop*'
ORDER BY ts;
SELECT * FROM trusty_tee_cpu_timeline;
