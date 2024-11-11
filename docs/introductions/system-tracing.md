# System tracing

A powerful use of Perfetto is to collect tracing information from many different
data sources on a single system and combine them all into a single trace. This
allows debugging complex problems which might span multiple processes, across
the kernel boundary or even interactions between hardware and software.

Perfetto has support for many data sources out of the box but the exact list
varies depending on the operating system you are running on.

<?tabs>

TAB: Android

Android Perfetto is the default tracing system on Android. This means it is
deeply integrated throughout the operating system and there are a wide variety
of tracing data sources available out of the box.

Some of the most important and widely user ones include:

**[Linux kernel ftrace](https://www.kernel.org/doc/Documentation/trace/ftrace.txt)**

ftrace is the Linux kernel's tracing system and provides detailed information
about what the kernel is doing. This includes information like:

- Scheduling

TLDR: even you are an Android app or platform developer, ftrace will have useful
information for you! And of course, if you are kernel developer, ftrace will be
absolutely critical to your debugging experience.

**android.os.Trace instrumentation (atrace)**

**[Frame timeline](/docs/data-sources/frametimeline)**

**logcat**

TAB: Linux

**[Linux kernel ftrace](https://www.kernel.org/doc/Documentation/trace/ftrace.txt)**

**Perfetto SDK intrumentation**

TAB: Windows

Maybe ETW but otherwise none.

**Perfetto SDK intrumentation**

TAB: MacOS

None but point to instruments.

**Perfetto SDK intrumentation**

</tabs?>
