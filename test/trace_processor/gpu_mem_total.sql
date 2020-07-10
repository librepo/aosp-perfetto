SELECT t.name, c.ts, p.pid, CAST(c.value as INT) as value
FROM counter c
JOIN process_counter_track t ON c.track_id = t.id
JOIN process p USING (upid)
ORDER BY ts
