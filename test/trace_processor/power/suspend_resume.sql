SELECT
  s.ts,
  s.dur,
  s.name AS action
FROM
  slice AS s
  LEFT JOIN
  process_track AS pt
  ON s.track_id = pt.id
WHERE
  pt.name = 'suspend_resume_action'
ORDER BY s.ts;
