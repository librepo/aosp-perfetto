select ts, dur, name, key, frame_id, string_value as layer_name
from gpu_slice
left join args
on gpu_slice.arg_set_id=args.arg_set_id and args.key='layer_name'
