- [Introduction](#)

  - [What is Perfetto?](README.md)
  - [What is Tracing?](tracing-101.md)
  - [Who uses Perfetto?](contributing/perfetto-in-the-press.md)

- [Getting started](#)

  - [Trace Recording](#)

    - [Overview](starter/recording/overview.md)
    - [System Tracing](starter/recording/system-tracing.md)
    - [In-App Tracing](starter/recording/in-app-tracing.md)
    - [Memory Profiling](starter/recording/memory-profiling.md)
    - [CPU Profiling](starter/recording/cpu-profiling.md)

  - [Trace Instrumentation](#)

    - [Overview](starter/instrumentation/overview.md)
    - [Perfetto SDK](starter/instrumentation/sdk.md)
    - [Android atrace](starter/instrumentation/atrace.md)
    - [Linux ftrace](starter/instrumentation/ftrace.md)

  - [Ad-hoc Analysis & Viz](#)

    - [Overview](starter/adhoc/overview.md)
    - [Non-Perfetto formats](starter/adhoc/other-formats.md)
    - [Converting to Perfetto](starter/adhoc/converting.md)

<!--
  - [Instrumentation](#)

    - [Tracing SDK](instrumentation/tracing-sdk.md)
    - [Track events](instrumentation/track-events.md) -->

- [Learning more](#)

  - [Recording](#)

    - [Recording Modes](#)
    - [Data Sources](#)
    - [Combining App & System](#)
    - [Mix'n'match Tracing](#)

  - [Single Trace Analysis](#)

    - [PerfettoSQL Overview](#)
    - [PerfettoSQL Standard Library](analysis/stdlib-docs.autogen)
    - [Trace Processor (Python)](analysis/trace-processor-python.md)

  - [Multi Trace Analysis](#)

    - [Batch Trace Processor](analysis/batch-trace-processor.md)
    - [Bigtrace](deployment/deploying-bigtrace-on-a-single-machine.md)
    - [Bigtrace on Kubernetes](deployment/deploying-bigtrace-on-kubernetes.md)

  - [Trace Visualization](#)

    - [Perfetto UI](visualization/perfetto-ui.md)
    - [Perfetto UI plugins](contributing/ui-plugins.md)
    - [Opening large traces](visualization/large-traces.md)
    - [Deep linking](visualization/deep-linking-to-perfetto-ui.md)
    - [Debug tracks](analysis/debug-tracks.md)

  - [Case studies](#)

    - [Debugging memory usage](case-studies/memory.md)

- [Diving deep](#)

  - [Trace Recording](#)

    - [Memory Data sources](#)

      - [Native Heap profiler](data-sources/native-heap-profiler.md)
      - [Java heap dumps](data-sources/java-heap-profiler.md)
      - [Counters and events](data-sources/memory-counters.md)

    - [Ftrace Data Sources](#)

      - [Scheduling events](data-sources/cpu-scheduling.md)
      - [System calls](data-sources/syscalls.md)
      - [Frequency scaling](data-sources/cpu-freq.md)

    - [Android Data Sources](#)

      - [Atrace](data-sources/atrace.md)
      - [Logcat](data-sources/android-log.md)
      - [Frame Timeline](data-sources/frametimeline.md)
      - [Battery counters and rails](data-sources/battery-counters.md)
      - [Boot Tracing](case-studies/android-boot-tracing.md)
      - [Other data sources](data-sources/android-game-intervention-list.md)
      - [Android Version Notes](reference/android-version-notes.md)

    - [Protos Reference](#)

      - [Trace Config Proto](reference/trace-config-proto.autogen)
      - [Trace Packet Proto](reference/trace-packet-proto.autogen)

    - [Command Line Reference](#)

      - [perfetto cmdline](reference/perfetto-cli.md)
      - [heap_profile cmdline](reference/heap_profile-cli.md)

  - [Perfetto SDK](#)

    - [Interceptors](instrumentation/interceptors.md)

  - [Trace Processor](#)

    - [Trace Processor (C++)](analysis/trace-processor.md)
    - [PerfettoSQL Syntax](analysis/perfetto-sql-syntax.md)
    - [PerfettoSQL Prelude tables](analysis/sql-tables.autogen)
    - [PerfettoSQL Built-ins](analysis/builtin.md)
    - [Trace-based Metrics](analysis/metrics.md)
    - [Stats Table Reference](analysis/sql-stats.autogen)

  - [Perfetto UI](#)

    - [Pivot tables](analysis/pivot-tables.md)

  - [Contributing](#)

    - [Getting started](contributing/getting-started.md)
    - [Build instructions](contributing/build-instructions.md)
    - [Running tests](contributing/testing.md)
    - [Common tasks](contributing/common-tasks.md)

  - [Design documents](#)

    - [Recording](#)

      - [API and ABI surface](design-docs/api-and-abi.md)
      - [Life of a tracing session](design-docs/life-of-a-tracing-session.md)
      - [ProtoZero](design-docs/protozero.md)
      - [Security model](design-docs/security-model.md)

    - [Trace analysis](#)

      - [Batch Trace Processor](design-docs/batch-trace-processor.md)

    - [Heap profiling](#)

      - [Heapprofd design](design-docs/heapprofd-design.md)
      - [Heapprofd wire protocol](design-docs/heapprofd-wire-protocol.md)
      - [Heapprofd sampling](design-docs/heapprofd-sampling.md)

    - [Infra](#)

      - [Perfetto CI](design-docs/continuous-integration.md)

  - [Team documentation](#)

    - [UI release process](visualization/perfetto-ui-release-process.md)
    - [UI development hints](contributing/ui-development.md)
    - [Releasing the SDK](contributing/sdk-releasing.md)
    - [Chrome branches](contributing/chrome-branches.md)
    - [Statsd Checkpoint Atoms](design-docs/checkpoint-atoms.md)
    - [Embedding Perfetto](contributing/embedding.md)

    <!-- - [Synthetic TrackEvent](reference/synthetic-track-event.md) -->
