# Recording system traces with Perfetto

_In this page, you'll learn to collect a system level trace with Perfetto, use
the Perfetto UI to view it and query its contents programatically with
PerfettoSQL._

A powerful use of Perfetto is to collect tracing information from many different
data sources on a single system and combine them all into a single trace. This
allows debugging complex problems which might span multiple processes, between
an app and the OS or even interactions between hardware and the OS.

NOTE: system tracing with Perfetto is only supported on **Android** and
**Linux**; Perfetto supports Windows and macOS but does not have any integration
with system-level data sources meaning traces will be empty by default.

## Collecting your first trace

<?tabs>

TAB: Android (Perfetto UI)

Video explaining how to collect the trace:
- Go to record tab
- Select simple trace
- Select data sources
- Click record
- Swipe around on phone
- Hit complete

Text summary of the video.

TAB: Android (command line)

Download record_android_trace script.
Collect the trace.

TAB: Linux (command line)

Download tracebox.
Collect a trace.

</tabs?>

## Viewing your first trace

Video: If collected trace on Android. Will automatically have been opened.
Otherwise click "Open Trace" button and choose the trace. Explain the sections
Explain the threads/processes sections Explain that userspace instrumentation is
not available by default on Linux

Text summary of video

## Querying your first trace

Video:

Text summary of the video.

## Customizing trace configuration

Show how to use pbtxt configs instead of short command line.

## Next steps

Learn more about recording:

- Data sources
- Trace types

Learn more about trace analysis:

- PerfettoSQL
- Python API for programatic analysis
