select ts, tid, EXTRACT_ARG(arg_set_id, 'io_wait') as io_wait
from instant
join thread USING (utid)
where instant.name = 'sched_blocked_reason'