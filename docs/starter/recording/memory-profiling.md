# Recording Memory Profiles with Perfetto

_In this page, you'll learn how to both profile a native (C/C++/Rust) binary
with Perfetto's heap profiling tooling collect a Java heap dump from a Android
app or system process. You'll view the collected trace with the Perfetto UI and
query it's contents programatically with PerfettoSQL._

The memory use of a process plays a key but often non-obvious role in the
performance of processes. Understanding where and how your process is using
memory can give significant insight to understand why your process may be
running slower than you expect. It can allow to make your program
more efficient.

Perfetto uses two complementary techniques for understanding memory use: **heap
profiling** for native languages like C, C++ and Rust and **heap dumps** for
Java and other JVM languages which are garbage collected.

## Native (C/C++/Rust) Heap Profling

Native languages like C/C++/Rust commonly allocate and deallocate memmory at the
lowest level by using OS library functions called `malloc` and `free`. Native
heap profiling works by _intercepting_ calls to these functions and injecting
code which keeps track of the callstack where the memory was allocated and how
the

NOTE: native heap profiling with Perfetto only works on Android and Linux; this
is due to the techniques we use to intercept malloc and free only working on
these operating systems.

### Collecting your first heap profile

<?tabs>

TAB: Android

Use heap_profile script

TAB: Linux

Use heap_profile script

</tabs?>

### Visualizing your first heap profile

Video: open trace in the UI

### Analysing your first heap profile

Video: run queries in UI

## Java/JVM Heap Dumps

NOTE: Java heap dumps with Perfetto only works on Android. This is due to the
deep integration with the JVM (Android Runtime - ART) required to effficiently
capture a heap dump without impacting the performance of the process.

### Collecting your first heap dump

Use java_heap_dump script

### Visualizing your first heap dump

Video: open trace in the UI

### Analysing your first heap dump

Video: run queries in UI

## Next steps

Link to memory case study for Android
