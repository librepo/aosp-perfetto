SELECT track.name AS track_name, "ts","dur",internal_slice.name AS slice_name,"depth", internal_slice.arg_set_id, "flat_key",
       "string_value", gpu_slice.context_id, "render_target", "submission_id", "hw_queue_id"
FROM gpu_track
LEFT JOIN track ON gpu_track.track_id=track.id
LEFT JOIN internal_slice ON gpu_track.track_id=internal_slice.ref
INNER JOIN gpu_slice USING(slice_id)
LEFT JOIN args ON internal_slice.arg_set_id = args.arg_set_id
ORDER BY "ts";
