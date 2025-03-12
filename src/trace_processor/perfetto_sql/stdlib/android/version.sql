CREATE PERFETTO FUNCTION _android_sdk_version()
RETURNS LONG AS
SELECT
  int_value AS sdk_version
FROM metadata
WHERE
  name = 'android_sdk_version';
