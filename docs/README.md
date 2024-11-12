# What is Perfetto?

Perfetto is a fully open source suite of tools to help debug functional and
performance issues. It consists of:

- **High-performance tracing daemon** capable of combining tracing information
  from many processes into a unified trace.
- **Low-overhead tracing SDK** for annotating app/system level code to provide
  context on what is going on under the hood.
- **OS level tracing on Android/Linux** for collecting critical debugging data
  from the operating system.
- **Fully local, browser-based UI** designed for visualizing data on a timeline,
  regardless of whether it was collected with Perfetto recording tooling.
- **SQL-based analysis library** designed for programatically analyzing data on
  a timeline, regardless of whether it was collected with Perfetto recording
  tooling.

## Why would you use Perfetto?

Perfetto is extremely flexible so there are countless ways to use it. Broadly
speaking though, uses fall into a few archetypes:

**App tracing and profiling**

**OS/system tracing and profiling**

**Visualization of arbitrary time-based data**

Perfetto's analysis and visualziation tooling can be used independently of
recording stack. If data has a time component, the Perfetto UI is a good fit for
visualizing it.

## Why would you **not** use Perfetto?

- Lowest overhead tracing
- OS level trace recording on Windows/Mac

## Who uses Perfetto?

Android

Chrome

This a partial collection of the talks, blogposts, presentations, and articles
that mention Perfetto.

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

## Where do I learn more?

As above, where you go depends on what you are looking to get out of Perfetto

## How do I get help or report bugs?

For bugs affecting Android or the tracing internals:

- Googlers: use the internal bug tracker go/perfetto-bugs
- Non-Googlers: use GitHub issues.
