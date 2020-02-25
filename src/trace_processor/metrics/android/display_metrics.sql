CREATE VIEW same_frame AS
SELECT COUNT(name) AS total_duplicate_frames
FROM counters
WHERE name='SAME_FRAME'
AND value=1;

CREATE VIEW display_metrics_output AS
SELECT AndroidDisplayMetrics(
    'total_duplicate_frames', (SELECT total_duplicate_frames 
                            FROM same_frame)
);