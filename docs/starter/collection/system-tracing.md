# System tracing

_In this page, you'll learn to collect a system level trace with Perfetto, use
the Perfetto UI to view it and query its contents programatically with
PerfettoSQL. You'll also get a brief overview of the different types of data you
can collect with Perfetto._

A powerful use of Perfetto is to collect tracing information from many different
data sources on a single system and combine them all into a single trace. This
allows debugging complex problems which might span multiple processes, between
an app and the OS or even interactions between hardware and the OS.

NOTE: system tracing with Perfetto is only supported on **Android** and
**Linux**; Perfetto supports Windows and macOS but does not have any integration
with system-level data sources meaning traces will be empty by default.

## Collecting your first trace

## Viewing your first trace

## Querying your first trace

## Collection from the command line

<?tabs>

TAB: Android

foo

TAB: Linux

foo

</tabs?>

## Customizing trace collection

### Tracing modes

### Data sources

<?tabs>

TAB: Android

Android Perfetto is the default tracing system on Android. This means it is
deeply integrated throughout the operating system and there are a wide variety
of tracing data sources available out of the box.

**Linux kernel ftrace**

ftrace is the Linux kernel's tracing system and provides detailed information
about what the kernel is doing. The most widely used data from ftrace is the
*scheduling timeline* which is information about the scheduling state of every
thread on the system. Scheduling often critical to understand why an app
might be slow: is it because the program is doing too much work or because it is
waiting for some other thread and/or process to respond?

Beyond scheduling, ftrace provides a lot of other infomration: the
frequency of the CPUs, whether the device was suspended (i.e. in deep sleep),
the system calls made by threads and much much more.

https://www.kernel.org/doc/Documentation/trace/ftrace.txt

**android.os.Trace instrumentation (atrace)**

[android.os.Trace](https://developer.android.com/reference/android/os/Trace) is
an API which lets apps instrument their codebase with

**Frame timeline**

[](/docs/data-sources/frametimeline)

**logcat**

**/proc and /sys interfaces**

TAB: Linux

**Linux kernel ftrace**

https://www.kernel.org/doc/Documentation/trace/ftrace.txt

**/proc and /sys interfaces**

**Perfetto SDK intrumentation**

</tabs?>

## Next steps
