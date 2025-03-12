CREATE PERFETTO FUNCTION _is_linux_trace()
RETURNS LONG AS
SELECT
  count() = 1
FROM metadata
WHERE
  name = 'system_name' AND str_value = 'Linux';
