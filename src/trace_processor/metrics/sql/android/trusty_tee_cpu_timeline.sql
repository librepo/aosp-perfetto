SELECT
  ts,
  dur,
  cpu,
  priority,
  name
FROM sched JOIN thread USING (utid)
WHERE name LIKE '%trusty-nop%'
ORDER BY ts;
