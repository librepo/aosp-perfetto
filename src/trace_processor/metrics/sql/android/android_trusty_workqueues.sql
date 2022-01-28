-- Gather the `nop_work_func` slices and extract the arg that indicates which
-- CPU they each ran on. This will allow us to group the slices by CPU, rather
-- than being grouped by thread as they are normally.
DROP VIEW IF EXISTS android_trusty_workqueues;
CREATE VIEW android_trusty_workqueues AS
SELECT
  name,
  ts,
  dur,
  EXTRACT_ARG(arg_set_id, 'cpu') as cpu
FROM slice
WHERE slice.name GLOB 'nop_work_func*';

-- Generate the event table that is used by the UI to create tracks from the
-- metric.
--
-- HACK: We order the slices in the output table by CPU in order work around a
-- bug that causes the resulting tracks to render incorrectly if CPU 0 isn't the
-- first one listed.
DROP VIEW IF EXISTS android_trusty_workqueues_event;
CREATE VIEW android_trusty_workqueues_event AS
SELECT
  'slice' as track_type,
  name as slice_name,
  ts,
  dur,
  'Cpu ' || cpu as track_name,
  'Trusty Workqueues' as group_name
FROM android_trusty_workqueues
ORDER BY cpu, ts;

-- Generate the final metric output. This is empty because we're only using the
-- metric to generate custom tracks, and so don't have any aggregate data to
-- generate.
DROP VIEW IF EXISTS android_trusty_workqueues_output;
CREATE VIEW android_trusty_workqueues_output AS
SELECT AndroidTrustyWorkqueues();
