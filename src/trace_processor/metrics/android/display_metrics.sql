CREATE VIEW same_frame AS
SELECT COUNT(name) AS total_same_frames
FROM counters
WHERE name='SAME_FRAME'
AND value=1;

CREATE VIEW display_metrics_output AS
SELECT DisplayMetrics(
    'total_same_frames', (SELECT total_same_frames 
                            FROM same_frame)
);