select "ts","dur","name","flat_key","string_value"
from internal_slice
left join args
on internal_slice.arg_set_id=args.arg_set_id and (args.flat_key="layer_name")