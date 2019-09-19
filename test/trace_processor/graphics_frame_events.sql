select scope, track.name as track_name, ts, dur, internal_slice.name as slice_name, frame_id, key, string_value as layer_name
from gpu_track
left join track on gpu_track.track_id=track.id
left join internal_slice on gpu_track.track_id=internal_slice.ref
left join gpu_slice using(slice_id)
left join args on internal_slice.arg_set_id=args.arg_set_id and args.key='layer_name'
