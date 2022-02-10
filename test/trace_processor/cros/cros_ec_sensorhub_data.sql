SELECT t.name, c.ts, c.value, args_num.int_value, args_EC.int_value, args_AP.int_value
FROM counter c
JOIN track t ON c.track_id = t.id
JOIN args args_num ON c.arg_set_id = args_num.arg_set_id and args_num.key = "ec_num"
JOIN args args_EC ON c.arg_set_id = args_num.arg_set_id and args_EC.key = "EC_delta"
JOIN args args_AP ON c.arg_set_id = args_num.arg_set_id and args_AP.key = "AP_delta"
WHERE t.name LIKE 'cros_ec.cros_ec_sensorhub_data%';

