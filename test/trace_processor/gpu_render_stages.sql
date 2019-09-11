SELECT "ts","dur","ref","ref_type","name","depth", slice.arg_set_id, "flat_key", "string_value"
FROM slice
LEFT JOIN args ON slice.arg_set_id = args.arg_set_id
ORDER BY "ts";
