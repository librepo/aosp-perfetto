select id, name, map_name, parent_id, depth, cumulative_size,
cumulative_alloc_size, cumulative_count, cumulative_alloc_count,
size, alloc_size, count, alloc_count, source_file, line_number
from experimental_flamegraph
where profile_type = "perf" and 7679448556485 <= ts and ts <= 7689491063351 and upid = 30
