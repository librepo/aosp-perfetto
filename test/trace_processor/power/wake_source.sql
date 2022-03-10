SELECT ts, dur, name
FROM slice
JOIN track on slice.track_id = track.id
WHERE track.name GLOB 'Wakelock*'
