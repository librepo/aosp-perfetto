CREATE TABLE TMP AS
SELECT RUN_METRIC('android/process_metadata.sql');

SELECT upid, process_name, uid, shared_uid, package_name, version_code
FROM process_metadata_table
WHERE upid != 0;
