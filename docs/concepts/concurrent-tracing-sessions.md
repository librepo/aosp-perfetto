# Concurrent tracing sessions

Perfetto supports multiple concurrent tracing sessions.
Sessions are isolated from each other each and each session can choose a different mix of producers and data sources in its [config](config.md) and, in general, it will only receive events specified by that config.

However there are a few caveats to bear in mind with concurrent tracing sessions:
1. [Some data sources do not support concurrent sessions](#some-data-sources-do-not-support-concurrent-sessions)
2. [Some settings are per session while others are per producer](#some-settings-are-per-session-while-others-are-per-producer)
3. Due to the way atrace (the userland platform tracing mechanism on Android which powers os.Trace and ATRACE_*) works if session requests *any* atrace category or app it receives *all* atrace events enabled on the device.

## Some data sources do not support concurrent sessions

While all data sources implemented with the Perfetto SDK as well as most of the data sources provided by the Perfetto team (traced_probes) support concurrent tracing sessions others do not. This can be due to:
- HW or driver constraints
- Difficulty of implementing the config muxing

## Some settings are per session while others are per producer

Most buffer sizes and timings specified in the config are per session. For example the buffer [sizes](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/protos/perfetto/config/trace_config.proto;l=32?q=f:perfetto%20f:trace_config&ss=android%2Fplatform%2Fsuperproject%2Fmain).

However some parameters configure per-producer settings. For example the [size and layout](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/protos/perfetto/config/trace_config.proto;l=182;drc=488df1649781de42b72e981c5e79ad922508d1e5) of the shmem buffer between the producer and traced.
While that is general data source setting the same can apply to data source specific settings.
For example the ftrace [kernel buffer size and drain period](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/protos/perfetto/config/ftrace/ftrace_config.proto;l=32;drc=6a3d3540e68f3d5949b5d86ca736bfd7f811deff) are settings that have to be shared between all users of `traced_probes`.

Bear in mind that
- Some resources like the shmem buffers are shared by all sessions
- As suggested by the comments in linked code above some settings are best treated as 'hints' since another config may have already set them before you get a chance to.

## Atrace

Atrace an Android specific mechanism for doing userland instrumentation and the only available tracing prior to the introduction of the Perfetto SDK into Android.
It still powers [os.Trace]() (as used by platform and application Java code) and [ATRACE_*]() (as used by platform C++).

Atrace (both prior to Perfetto and via Perfetto) works as follows:
- Configuration:
  - Users choose zero or more 'category' from a hardcoded list
  - Users chose zero of package names including globs
- Each

Each category may enable a number of kernel ftrace events. For example the 'sched' atrace category enables the sched/sched_switch ftrace even. Kernel ftrace events do not suffer from the issue descirbed below 

https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/protos/perfetto/config/ftrace/ftrace_config.proto;l=32?q=buffer_size%20f:perfetto%20f:trace_config&sq=


