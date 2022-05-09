SELECT 'App_Deadline_Missed' AS jank_type, p.name AS process, COUNT(jank_type) AS 'jank_count'
FROM actual_frame_timeline_slice
LEFT JOIN process AS p
  USING (upid)
WHERE jank_type LIKE '%App Deadline Missed%'
GROUP BY process
