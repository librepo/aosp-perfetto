# Recording system traces with Perfetto

_This page will take you end-to-end through the lifecycle of a system trace:
from collecting it from an Android device or Linux machine, to visualizing it in
the Perfetto UI and finishing by querying it with PerfettoSQL._

A powerful use of Perfetto is to collect tracing information from many different
processes and data sources on a single machine and combine them all into a
single trace. This allows debugging complex problems which might span multiple
processes, between an app and the OS or even interactions between hardware and
the OS. These are called **system traces**, commonly abbreviated to just
**systraces**.

NOTE: Recording system traces with Perfetto is only supported out of the box on
**Android** and **Linux**. While many Perfetto tools (including the trace
collection daemons) work on Windows and macOS, there is no integration with
system-level data sources meaning traces are unlikely to be useful.

Inside Google, system traces are used extensively by teams working on Android to
understand the behaviour of Android platform components and to debug and
root-cause functional and performance issues both inside the operating system or
with app's interaction with system. System traces are also used by Google (1P)
App teams who want to understand their own execution and how the system
interacts with them.

## Recording your first system trace

In this section, we walk you through the process of recording a trace on an
Android device (connected toa) to some

<?tabs>

TAB: Android (Perfetto UI)

**Prerequisites**

- Any Android device running R+ (if on older versions, please see the command
  line tab instead)
- Desktop/Laptop with the device connected via a USB cable

Video explaining how to collect the trace:

- Go to record tab
- Select simple trace
- Select data sources
- Click record
- Swipe around on phone
- Hit complete

Text summary of the video.

- Navigate to [ui.perfetto.dev](https://ui.perfetto.dev/#!/record)
- Ensure your device is connected and select **Add ADB device**. Once your
  device has successfully paired (you may need to allow USB debugging on the
  device), select the **Start Recording** button.

From this page, select and turn on the data sources you want to include in the
trace. More detail about the different data sources can be found in the _Data
sources_ section of the docs.

![Record page of the Perfetto UI](/docs/images/record-trace.png)

If you are unsure, start by turning on **Scheduling details** under the **CPU**
tab.

Allow time for the trace to be collected (10s by default) and then you should
see the trace appear.

![Perfetto UI with a trace loaded](/docs/images/trace-view.png)

Your trace may look different depending on which data sources you enabled.

TAB: Android (command line)

Download record_android_trace script. Collect the trace.

**Prerequisites**

- `adb` (Android Debug Bridge) executable to be available on your `PATH`
  - ADB binaries for Linux, Mac or Windows can be downloaded from
    https://developer.android.com/studio/releases/platform-tools

If you are already familiar with `systrace` or `atrace`, both cmdline tools
support a systrace-equivalent syntax:

On Linux/Mac:

```bash
curl -O https://raw.githubusercontent.com/google/perfetto/main/tools/record_android_trace
chmod u+x record_android_trace

# See ./record_android_trace --help for more
./record_android_trace \
   -o trace_file.perfetto-trace \
   -t 30s \
   -b 64mb \
   sched freq idle am wm gfx view binder_driver hal dalvik camera input res memory
```

On Windows:

```bash
curl -O https://raw.githubusercontent.com/google/perfetto/main/tools/record_android_trace
python3 record_android_trace \
   -o trace_file.perfetto-trace
   -t 30s \
   -b 64mb \
   sched freq idle am wm gfx view binder_driver hal dalvik camera input res memory
```

TAB: Linux (command line)

Download tracebox. Collect a trace.

Perfetto can capture system traces on Linux. All ftrace-based data sources and
most other procfs / sysfs-based data sources are supported.

Currently there are no packages or prebuilts for Linux. In order to run Perfetto
on Linux you need to build it from source.

## Building from source

1. Check out the code:

```bash
git clone https://android.googlesource.com/platform/external/perfetto/ && cd perfetto
```

2. Download and extract build dependencies:

```bash
tools/install-build-deps
```

_If the script fails with SSL errors, try upgrading your openssl package._

3. Generate the build configuration

```bash
tools/gn gen --args='is_debug=false' out/linux
# Or use `tools/setup_all_configs.py` to generate more build configs.
```

4. Build the Linux tracing binaries (On Linux it uses a hermetic clang
   toolchain, downloaded as part of step 2):

```bash
tools/ninja -C out/linux tracebox traced traced_probes perfetto
```

## Capturing a trace

Due to Perfetto's [service-based architecture](/docs/concepts/service-model.md),
in order to capture a trace, the `traced` (session daemon) and `traced_probes`
(probes and ftrace-interop daemon) need to be running. As per Perfetto v16, the
`tracebox` binary bundles together all the binaries you need in a single
executable (a bit like `toybox` or `busybox`).

#### Capturing a trace with ftrace and /proc pollers, no SDK

If you are interested in overall system tracing and are not interested in
testing the SDK, you can use `tracebox` in autostart mode as follows:

```bash
out/linux/tracebox -o trace_file.perfetto-trace --txt -c test/configs/scheduling.cfg
```

#### Testing the SDK integration in out-of-process tracing mode (system mode)

If you are using the Perfetto [tracing SDK](/docs/instrumentation/tracing-sdk)
and want to capture a fused trace that contains both system traces events and
your custom app trace events, you need to start the `traced` and `traced_probes`
services ahead of time and then use the `perfetto` cmdline client.

For a quick start, the [tools/tmux](/tools/tmux) script takes care of building,
setting up and running everything. As an example, let's look at the process
scheduling data, which will be obtained from the Linux kernel via the [ftrace]
interface.

[ftrace]: https://www.kernel.org/doc/Documentation/trace/ftrace.txt

1. Run the convenience script with an example tracing config (10s duration):

```bash
tools/tmux -c test/configs/scheduling.cfg -C out/linux -n
```

This will open a tmux window with three panes, one per the binary involved in
tracing: `traced`, `traced_probes` and the `perfetto` client cmdline.

2. Start the tracing session by running the pre-filled `perfetto` command in the
   down-most [consumer] pane.

3. Detach from the tmux session with `Ctrl-B D`,or shut it down with
   `tmux kill-session -t demo`. The script will then copy the trace to
   `/tmp/trace.perfetto-trace`, as a binary-encoded protobuf (see
   [TracePacket reference](/docs/reference/trace-packet-proto.autogen)).

## Visualizing the trace

We can now explore the captured trace visually by using a dedicated web-based
UI.

NOTE: The UI runs in-browser using JavaScript + Web Assembly. The trace file is
**not** uploaded anywhere by default, unless you explicitly click on the 'Share'
link. The 'Share' link is available only to Googlers.

1. Navigate to [ui.perfetto.dev](https://ui.perfetto.dev) in a browser.

2. Click the **Open trace file** on the left-hand menu, and load the captured
   trace (by default at `/tmp/trace.perfetto-trace`).

3. Explore the trace by zooming/panning using WASD, and mouse for expanding
   process tracks (rows) into their constituent thread tracks. Press "?" for
   further navigation controls.

Alternatively, you can explore the trace contents issuing SQL queries through
the [trace processor](/docs/analysis/trace-processor).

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
