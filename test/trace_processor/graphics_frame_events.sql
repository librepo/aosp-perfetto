select "ts","dur","ref","name","flat_key","int_value","string_value"
from internal_slice
left join args on internal_slice.arg_set_id=args.arg_set_id and (args.flat_key="frame_number" or args.flat_key="layer_name")