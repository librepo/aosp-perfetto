DROP VIEW IF EXISTS trusty_tee_cpu_timeline;
CREATE PERFETTO VIEW trusty_tee_cpu_timeline AS
SELECT
     'slice' as track_type,
     'Trusty TEE CPU Timeline' AS track_name,
     ts,
     dur,
     cpu,
     priority,
     thread.utid AS track_id,
     thread.name AS slice_name
FROM sched
JOIN thread USING (utid)
WHERE name LIKE '%trusty-nop%'
ORDER BY ts;
SELECT * FROM trusty_tee_cpu_timeline;
