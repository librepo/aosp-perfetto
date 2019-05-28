Writing Perfetto based metrics
=============

Contents
---------
1. Background
2. The Perfetto Metrics Platform
3. Writing your first metric - step by step
5. Breaking down and composing metrics (TBD)
6. Adding a new metric or editing an existing metric (TBD)
7. Running a metric over a set of traces (TBD)
8. Metrics platform as an API (TBD)

Background
---------
While traces are useful to root-cause known issues indicated by metrics, traces
can themselves be used to compute metrics in applications where the cost of
tracing is not prohbitive; examples include benchmarks, lab tests and tests on
small scale populations. In these cases, metrics computed from the trace allow
for direct root-causing when a regression is detected.

The Perfetto Metrics Platform
----------
The Perfetto metrics platform is a subsystem of the Perfetto [trace
processor](docs/trace-processor.md) which allows metrics authors to write SQL
queries to generate the metrics in the form of Protobuf messages.

We strongly encourage all metrics dervied on Perfetto traces to be added to the
Perfetto repo unless there is a clear usecase (generally confidentiality) why
these metrics should not be publicly available.

In return for upstreaming metrics, authors will have first class support for
running metrics locally, the ability to run their metrics on large datasets of
traces (Googlers only - see below for details) and the confidence that their
metrics will remain stable as trace processor is developed.

For example, generating the full (a human readable) set of Android memory
metrics on a trace is as simple as:
```shell
<path to shell>/trace_processor_shell --run-metrics android_mem --metric-textproto <path to trace>
```
(Googlers: go here for the path for a prebuilt trace processor shell; external
contributors: go [here](docs/trace-processor.md) for instructions for
building trace processor shell)

As well as scaling upwards while developing from running on a single trace
locally to running on a large set of traces, the reverse is also very useful.
When an anomaly is observed in the metrics of a lab benchmark, you can simply
download a representative trace and run the same metric locally in shell.

Since the same code is running locally and remotely, you can be confident in
reproducing the issue and use the power of trace processor and the Perfetto UI
to identify the problem!

Writing your first metric: A Step by Step Guide
----------
So, as a metric author who is now sold on the benefits of writing trace based
metrics on the platform, how should you start writing your first metric?
Well all you need is access to the trace processor shell (Googlers here,
external here) and some familiarity with SQL and you're ready to start!

Suppose we want a write a metric which computes the CPU time for every process
in the trace and gives me the names of the top 5 processes (by CPU time)
and the number of threads which were associated with those processes over its
lifetime.

### Step 1
As all metrics in the metrics platform are defined using protos, we need to
think about what metric would be represented as a proto. For our metric,
we clearly want some notion of a process name along with its CPU time and
number of threads.

Let's create a basic proto message called ProcessInfo with those three
fields:
```protobuf
message ProcessInfo {
  optional string process_name = 1;
  optional uint64 cpu_time_ms = 2;
  optional uint32 num_threads = 3;
}
```

Next, we need a wrapping message which will hold the repeated field containing
the top 5 processes.
```protobuf
message TopFiveProcesses {
  repeated ProcessInfo process_info = 1;
}
```

Finally, we define an extension to the root proto for all metrics in the
platform, the [TraceMetrics]() proto.
```protobuf
extend TraceMetrics {
  optional TopFiveProcesses top_five_processes = 450;
}
```
Having a root proto like TraceMetrics allows us to compute multiple metrics o
the same trace and populate a single proto - something we will use later in this
guide!

*Notes:*
* The field ids 450-500 are reserved for local development so you can use
any of them as the field id for the extension field.
* The choice of field name here is important our SQL file and the final
table we generate in SQL will be based on this name!

Putting everything together, along with some header information we get:
```protobuf
syntax = "proto2";
option optimize_for = LITE_RUNTIME;

package perfetto.protos;

import "perfetto/metrics/metrics.proto";

message ProcessInfo {
  optional string process_name = 1;
  optional int64 cpu_time_ms = 2;
  optional uint32 num_threads = 3;
}

message TopFiveProcesses {
  repeated ProcessInfo process_info = 1;
}

extend TraceMetrics {
  optional TopFiveProcesses top_five_processes = 450;
}
```

*Notes:*
* Don't worry about the import of metrics.proto; you do not need this file in
  your working directory! It will be resolved by trace processor to the correct
  file using its internal proto knowledge.
* Using proto2 is required to remain consistent with the semantics of rest of
  trace processor's metrics.
* Using the lite runtime is required to correctly resolve the import of the
  metrics.proto file.

Save this file as <your project folder>/top_five_processes.proto (the name of
this file is not important).

### Step 2
Now we have the metric shaped as a proto file, we can get down to the task
of writing the SQL to generate it!

First, let's write the SQL to generate the table of the top 5 processes ordered
by the sum of the CPU time they ran for and the number of threads which were
associated with the process.
```sql
CREATE VIEW top_five_processes_by_cpu
SELECT
  process.name as process_name,
  CAST(SUM(sched.dur) / 1e6 as INT64) as cpu_time_ms,
  COUNT(DISTINCT utid) as num_threads
FROM sched
INNER JOIN thread USING(utid)
INNER JOIN process USING(upid)
GROUP BY process.name
ORDER BY cpu_time_ms DESC
LIMIT 5;
```
That's a lot to take in one go! Let's break this query down:
1. The first table we get data from is the `sched` table. This contains all the
   scheduling data available in the trace. Each scheduling "slice" is associated
   with a thread which is uniquely identified in Perfetto traces using its
   `utid`. The two pieces of information which wee need from the sched table
   is the `dur` column - this is the amount of time the slice lasted - and the
   `utid` which we will use to join with the thread table.
2. The next table is the thread table. This gives us a lot of information which
   are not particularily interested (including its thread name) but it does give
   us the `upid` which refers to the process which hosts this thread.
3. The final table is the process table. From here, we can get the name of the
   process associated with the orginal sched slice we started from.
4. Now that we have the process, thread and duration for each sched slice, we
   want to collect all the slices for a single processes and sum up their
   durations to get the CPU time (dividing by 1e6 as sched's duration is
   in nanoseconds) and count the number of distinct threads.
5. Finally, we order by the cpu time and take limit to the top 5. And with that
   we've got our top 5 processes by CPU time!

### Step 3
Now that we've got our metric as an SQL table, we need to somehow turn it into
a proto. One of the big pain-points of writing proto based metrics is the
need to write a lot of manual boilerplate serialization code. This code is
repetitive, error-prone and distracts from the real focus which should be the
metrics themselves.

As part of the metrics platform, we have prioritised minimising this pain point.
As a result of this, we found a solution to allow metric authors to directly
generating protos from SQL using a very natural function call syntax.

Let's look at how it works for our table above.
```sql
CREATE VIEW top_five_processes_output AS
SELECT TopFiveProcesses(
  'process_info', (
    SELECT RepeatedField(
      ProcessInfo(
        'process_name', process_name,
        'cpu_time_ms', cpu_time_ms,
        'num_threads', num_threads
      )
    )
    FROM top_five_processes_by_cpu
  )
);
```
Almost like magic! Let's break this down again:
1. Starting from the inner-most SELECT statement, we see that we're writing
   what looks like a funciton call to the ProcessInfo function - this is no
   conincidence. In fact, for each proto that the metrics platform knows about,
   it generates a SQL function with the same name as the proto. This function
   takes key value pairs with the key as the name of the proto field to fill
   and the value being the data to store in the field. The output is the proto
   created by writing the fields described in the function! (*)

   In this case, we are essentially calling this function for each row in
   the `top_five_processes_by_cpu` table. The output of will be the fully filled
   ProcessInfo proto.

   The call to the `RepeatedField` function is the most interesting part and
   also the most important. In technical terms, `RepeatedField` is an aggregate
   function; practically, this means that it takes a full table of values and
   generates a single array which contains all the values passed to it.

   Therefore, the output of this whole SELECT statement is an array of
   5 ProcessInfo protos.
2. Next, we create the `TopFiveProcesses` proto. By now, the syntax should
   already feel what familiar; we are again calling the proto builder funciton
   to fill in the `process_info` field with the array of protos from the
   inner funciton.

   The output of this SELECT is a single `TopFiveProcesses` proto containing
   the ProcessInfos as a repeated field.
3. Finally, we generate our view. This view is specially named to allow the
   metrics platform to query it to obtain the root proto for each metric (in
   this case `TopFiveProcesses`). See the note below as to the pattern behind
   this view's name.

((*) - side note: this is not strictly true. To type-check the protos, we
also return some metadata about the type of the proto but this is unimportant
for metric authors)

*Note:*
* It is important that the views be named
  {name of TraceMetrics extension field}_output. This is the pattern used
  and expected by the metrics platform for all metrics


And that's all the SQL we need to write! Our final file should look like so:
```sql
CREATE VIEW top_five_processes_by_cpu AS
SELECT
  process.name as process_name,
  CAST(SUM(sched.dur) / 1e6 as INT64) as cpu_time_ms,
  COUNT(DISTINCT utid) as num_threads
FROM sched
INNER JOIN thread USING(utid)
INNER JOIN process USING(upid)
GROUP BY process.name
ORDER BY cpu_time_ms DESC
LIMIT 5;

CREATE VIEW top_five_processes_output AS
SELECT TopFiveProcesses(
  'process_info', (
    SELECT RepeatedField(
      ProcessInfo(
        'process_name', process_name,
        'cpu_time_ms', cpu_time_ms,
        'num_threads', num_threads
      )
    )
    FROM top_five_processes_by_cpu
  )
);
```
That's a lot we were able to do in less than 15 lines!

Save this file as <your project folder>/top_five_processes.sql (the name of
this file *is* important - see notes below).

*Notes:*
* The name of the SQL file should be the same as the name of TraceMetrics
  extension field. This is to allow the metrics platform to associated the
  proto extension field with the SQL which needs to be run to generate it.

### Step 4
This is the last step and where we get to see the results of our work!

For this step, all we need is a one(ish)-liner, invoking trace processor
shell (see above for how to get it):
```
<path to trace_processor_shell>/trace_processor_shell \
  --run-metrics top_five_processes \
  --register-metric <your project folder>/top_five_processes.sql \
  --extend-metrics-proto <your project folder>/top_five_processes.proto \
  --metric-textproto \
  <trace file to run metrics on> 2> /dev/null
```

This command should hopefully be self-explanatory. We're passing the SQL file
and the proto file and asking trace processor to run the metric with name
top_five_processes - this corresponds to the name of the TraceMetrics proto
field extension (which in turn corresponds to our SQL file name and SQL final
view name). We use the metric-textproto option to output human readable proto
output; if we omitted this flag, we'd instead get the serialized binary proto.

*Notes:*
* A good example trace for this metric is the Android example trace used by
  the Perfetto UI found [here](https://storage.googleapis.com/perfetto-misc/example_android_trace_30s_1)
* We're redirecting stderror to remove any noise from parsing the trace that
  trace processor generates.

If everything went successfully, you should see something like the following
(this is the output for the Android example trace linked above):
```
[perfetto.protos.top_five_processes] {
  process_info {
    process_name: "com.google.android.GoogleCamera"
    cpu_time_ms: 15154
    num_threads: 125
  }
  process_info {
    process_name: "sugov:4"
    cpu_time_ms: 6846
    num_threads: 1
  }
  process_info {
    process_name: "system_server"
    cpu_time_ms: 6809
    num_threads: 66
  }
  process_info {
    process_name: "cds_ol_rx_threa"
    cpu_time_ms: 6684
    num_threads: 1
  }
  process_info {
    process_name: "com.android.chrome"
    cpu_time_ms: 5125
    num_threads: 49
  }
}
```

### Conclusion
That finishes the introductory guide to writing an metric using the Perfetto
metrics platform! For more information about where to go next, the following
links may be useful:
* To understand what data is available to you and how the SQL tables are
  structured see the [trace processor](docs/trace-processor.md) docs.
* To see how you can use the RUN_METRIC function to extract common snippets of
  SQL and reuse them for writing bigger metrics, continue reading!
* To see how you can add your own metrics to the platform or edit an existing
  metric, continue reading!

Breaking down and composing metrics
----------
Coming soon!

Adding a new metric or editing an existing metric
----------
Coming soon!

Running a metric over a set of traces
----------
Coming soon!

Metrics platform as an API
----------
Coming soon!
