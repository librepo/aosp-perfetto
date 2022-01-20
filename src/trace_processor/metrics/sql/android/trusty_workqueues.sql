-- Gather the `nop_work_func` slices and their associated raw ftrace event in
-- order to determine which CPU the workqueue event happened on.
DROP VIEW IF EXISTS trusty_workqueue_slices;
CREATE VIEW trusty_workqueue_slices AS
SELECT
  slice.name as slice_name,
  slice.ts,
  dur,
  raw.cpu
FROM slice
JOIN raw
  on slice.ts = raw.ts
WHERE slice.name LIKE 'nop_work_func%';

-- Generate the event table needed to display the metric as a track in the
-- Perfetto UI.
DROP VIEW IF EXISTS trusty_workqueues_event;
CREATE VIEW trusty_workqueues_event AS
SELECT
  'slice' as track_type,
  'Trusty Cpu ' || cpu as track_name,
  ts,
  dur,
  slice_name,
  'Trusty Workqueues' as group_name
FROM trusty_workqueue_slices;

-- Generate the final metric output. This is empty because we're only using the
-- metric to generate custom tracks, and so don't have any aggregate data to
-- generate.
DROP VIEW IF EXISTS trusty_workqueues_output;
CREATE VIEW trusty_workqueues_output AS
SELECT TrustyWorkqueue();
