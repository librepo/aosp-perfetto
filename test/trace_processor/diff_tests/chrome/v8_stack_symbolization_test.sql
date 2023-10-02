SELECT *
FROM 
  v8_stack_frame AS f,
  v8_code AS c
    ON (f.v8_code_id = c.id),
  v8_isolate AS i
    ON (c.v8_isolate_id=i.id),
  v8_function AS func
    ON (c.v8_function_id = func.id),
  v8_script AS s
    ON (func.v8_script_id = s.id);