CREATE PERFETTO VIEW pkvm_hypervisor_events (
  -- Id of the corresponding slice in slices table.
  slice_id JOINID(slice.id),
  -- CPU that entered hypervisor.
  cpu LONG,
  -- Timestamp when CPU entered hypervisor.
  ts TIMESTAMP,
  -- How much time CPU spent in hypervisor.
  dur DURATION,
  -- Reason for entering hypervisor (e.g. host_hcall, host_mem_abort), or NULL if unknown.
  reason STRING
) AS
SELECT
  slices.id AS slice_id,
  cpu_track.cpu AS cpu,
  slices.ts AS ts,
  slices.dur AS dur,
  extract_arg(slices.arg_set_id, 'hyp_enter_reason') AS reason
FROM slices
JOIN cpu_track
  ON cpu_track.id = slices.track_id
WHERE
  slices.category = 'pkvm_hyp';
