# Recording CPU profiles with Perfetto

_In this page, you'll learn how to collect a CPU profile (AKA stack samples) of
the `ls` binary, use the Perfetto UI to view it and query its contents
programatically with PerfettoSQL_

CPU profiling

NOTE: CPU profiling with Perfetto is only supported on **Android** and **Linux**
as Perfetto relies on the
[`perf` Linux kernel API](https://perfwiki.github.io/main/) for collecting the
profiling data.

## Collecting your first CPU profile

<?tabs>

TAB: Android

Download cpu_profile script

Use it to collect a profile

TAB: Linux

Download cpu_profile script

Use it to collect a profile

</tabs?>

## Visualizing your first CPU profile

Video: open trace in the UI

## Analysing your first CPU profile

Video: run queries in UI

## Next steps

Link to cpu profiling docs? Link to simpleperf + formats docs
