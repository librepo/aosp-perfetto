SELECT *
FROM 
  v8_stack_frame,
  v8_instruction_stream
    ON (v8_stack_frame.v8_instruction_stream_id = v8_instruction_stream.id),
  v8_code
    ON (v8_instruction_stream.v8_code_id = v8_code.id),
  v8_isolate
    ON (v8_code.v8_isolate_id=v8_isolate.id),
  v8_function
    ON (v8_code.v8_function_id = v8_function.id),
  v8_script
    ON (v8_function.v8_script_id = v8_script.id);