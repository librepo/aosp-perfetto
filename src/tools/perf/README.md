# Perf Data parser

**All the code in this directory is WIP** 

## Backlog

Random collection of thoughts

* Do not send an iid for each counter
    * Trace writer should be able to determine the counters in the constructor
      from the Attributes
* Use buildId for mappings
* Create a dedicated class for taking care of mappings
* Properly handle event streams with no TID information
* Always dump mapping information into the trace?
* `PERF_COUNTER_TRACK` is ill suited for counters that track TIDs
    * Have `PERF_COUNTER_TRACK` be a child of either `CPU_COUNTER_TRACK` or
    `THREAD_COUNTER_TRACK` depending on setup?
    * Have counter groups via an additional column (like arg_id) in the counter
      table. Maybe have a `PERF_COUNTER` child table.
* Crazy idea: Why not just ingest perf data directly into trace processor?
    * That is, have a new packet type for a perf data records.
* Have a `SectionReader` class to read data from a section. Instances returned
  by `PerfFileReader`.
    * What if two instances live at the same time and we read from both? Check
      fail?
    * All would me much easier (error handling, special casing) if we got rid of
      all the file reading business and we just read the entire file contents
      into memory?
* `TraceProcessor` could directly open perf data files, instead of having the
  manual step of converting to a trace file.
    * `TraceProcessor` can look at the magic header and trigger the conversion
