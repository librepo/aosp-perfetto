# What is Perfetto?

Perfetto is an open-source suite of debugging tools focusing on the use
**tracing** to help developers understand the behaviour of the complex systems
and root-cause functional and performance issues.

It consists of:

- **High-performance tracing daemon** for capturing tracing information from
  many processes into a unified trace file for offline analysis and
  visualization.
- **Low-overhead C tracing SDK** for annotating C/C++/Rust code to capture the
  the execution of functions and the changes in system state over time.
- **Deep OS-level probes on Android and Linux** for capturing wider system level
  (e.g. scheduling states, CPU frequencies, memory counters, IO events) context
  during the trace.
- **Fully local, browser-based UI** for visualizing large amounts of complex,
  interconnected data on a timeline (even if it was not collected with Perfetto
  recording tooling)
- **Powerful, SQL-based analysis library** for programatically analyzing large
  amounts of complex, interconnected data on a timeline (even if it was not
  collected with Perfetto recording tooling).

## Why would you use Perfetto?

Perfetto was designed from the ground up to act as the default tracing system
for Android.

- Android tracing and profiling
- Chrome tracing

Perfetto's flexibility makes it a good fit for the following:

- Linux tracing and memory/CPU profiling
- C/C++ app tracing

- **App tracing and profiling**

  **OS/system tracing and profiling**

  **Visualization of arbitrary time-based data**

However, Perfetto is an

F

Perfetto's analysis and visualziation tooling can be used independently of
recording stack. If data has a time component, the Perfetto UI is a good fit for
visualizing it.

## Why would you **not** use Perfetto?

- Lowest overhead tracing
- OS level trace recording on Windows/Mac

## Where do I get started on using Perfetto?

## Who else uses Perfetto?

Android

Chrome

Moreover, beyond these officially supported uses, Perfetto has been used widely
in the industry, both inside and outside Google. The following is a
non-exhaustive list of public mentions of Perfetto in blog posts, articles and
videos:

- [Google IO 2023 - What's new in Dart and Flutter](https://youtu.be/yRlwOdCK7Ho?t=798)
- [Google IO 2023 - Debugging Jetpack Compose](https://youtu.be/Kp-aiSU8qCU?t=1092)
- [Performance: Perfetto Traceviewer - MAD Skills](https://www.youtube.com/watch?v=phhLFicMacY)
  "On this episode of the MAD Skills series on Performance, Android Performance
  Engineer Carmen Jackson discusses the Perfetto traceviewer, an alternative to
  Android Studio for viewing system traces."
- [Performance and optimisation on the Meta Quest Platform](https://m.facebook.com/RealityLabs/videos/performance-and-optimization-on-meta-quest-platform/488126049869673/)
- [Performance testing through proportional traces ](https://www.jviotti.com/2022/09/07/performance-testing-through-proportional-traces.html)
- [Performance](https://www.twoscomplement.org/podcast/performance.mp3) An
  episode of the
  [Twoscomplement podcast](https://www.twoscomplement.org/#podcast) "Our most
  efficient podcast ever. Ben and Matt talk performance testing and optimization
  in fewer than 30 minutes."
- [Collabora: Profiling virtualized GPU acceleration with Perfetto](https://www.collabora.com/news-and-blog/blog/2021/04/22/profiling-virtualized-gpu-acceleration-with-perfetto/)
- [Snap: Client Tracing at Scale](https://www.droidcon.com/2022/06/28/client-tracing-at-scale/)
  "With the wide range of Android devices, it can be difficult to find the root
  cause of performance problems. By leveraging traces, we can begin to
  understand the exact circumstances that led to a poor user experience. We will
  discuss how we instrument our Snapchat app such that we can have the necessary
  signals for explainability. Additionally, we will describe how we incorporate
  tracing into our development process from local debugging, to performance
  tests and finally in production."
- [Microsoft: Perfetto tooling for analyzing Android, Linux, and Chromium browser performance](https://devblogs.microsoft.com/performance-diagnostics/perfetto-tooling-for-analyzing-android-linux-and-chromium-browser-performance-microsoft-performance-tools-linux-android/)

## How do I get help or report bugs?

For bugs affecting Android or the tracing internals:

- Googlers: use the internal bug tracker go/perfetto-bugs
- Non-Googlers: use GitHub issues.
