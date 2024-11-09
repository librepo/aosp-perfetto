- [Introduction](#)

  - [What is Perfetto?](README.md)
  - [What is Tracing?](tracing-101.md)
  - [Who uses Perfetto?](contributing/perfetto-in-the-press.md)

- [Getting started](#)

  - [Trace Collection](#)

    - [Overview](starter/collection/overview.md)
    - [System Tracing](starter/collection/system-tracing.md)
    - [Memory Profiling](starter/collection/memory-profiling.md)
    - [CPU Profiling](starter/collection/cpu-profiling.md)

  - [Trace Instrumentation](#)

    - [Overview](starter/instrumentation/overview.md)
    - [Android atrace](starter/instrumentation/atrace.md)
    - [Linux ftrace](starter/instrumentation/ftrace.md)
    - [Perfetto C SDK](starter/instrumentation/sdk.md)

  - [Ad-hoc Analysis & Viz](#)

    - [Overview](starter/adhoc/overview.md)
    - [Non-Perfetto formats](starter/adhoc/other-formats.md)
    - [Converting to Perfetto](starter/adhoc/converting.md)

- [Learning more](#)

  - [Data sources](#)

    - [Memory](#)

      - [Counters and events](data-sources/memory-counters.md)
      - [Heap profiler](data-sources/native-heap-profiler.md)
      - [Java heap dumps](data-sources/java-heap-profiler.md)

    - [CPU](#)

      - [Scheduling events](data-sources/cpu-scheduling.md)
      - [System calls](data-sources/syscalls.md)
      - [Frequency scaling](data-sources/cpu-freq.md)

    - [Power](#)

      - [Battery counters and rails](data-sources/battery-counters.md)

    - [Android](#)

      - [Atrace instrumentation](data-sources/atrace.md)
      - [Android log (logcat)](data-sources/android-log.md)
      - [Frame Timeline](data-sources/frametimeline.md)
      - [Boot Tracing](case-studies/android-boot-tracing.md)
      - [Other data sources](data-sources/android-game-intervention-list.md)

  - [Instrumentation](#)

    - [Tracing SDK](instrumentation/tracing-sdk.md)
    - [Track events](instrumentation/track-events.md)
    - [Interceptors](instrumentation/interceptors.md)

  - [Single trace analysis](#)

    - [PerfettoSQL]()
    - [Trace Processor (C++)](analysis/trace-processor.md)
    - [Trace Processor (Python)](analysis/trace-processor-python.md)

  - [Multi-trace analysis](#)

    - [Batch Trace Processor](analysis/batch-trace-processor.md)
    - [Bigtrace](deployment/deploying-bigtrace-on-a-single-machine.md)
    - [Bigtrace on Kubernetes](deployment/deploying-bigtrace-on-kubernetes.md)

  - [Trace visualization](#)

    - [Perfetto UI](visualization/perfetto-ui.md)
    - [Visualising large traces](visualization/large-traces.md)
    - [Deep linking to Perfetto UI](visualization/deep-linking-to-perfetto-ui.md)
    - [Perfetto UI release process](visualization/perfetto-ui-release-process.md)
    - [Pivot tables](analysis/pivot-tables.md)
    - [Debug tracks](analysis/debug-tracks.md)

  - [Case studies](#)

    - [Debugging memory usage](case-studies/memory.md)

- [Diving deep](#)

  - [Design documents](#)

    - [API and ABI surface](design-docs/api-and-abi.md)
    - [Batch Trace Processor](design-docs/batch-trace-processor.md)
    - [Heapprofd design](design-docs/heapprofd-design.md)
    - [Heapprofd wire protocol](design-docs/heapprofd-wire-protocol.md)
    - [Heapprofd sampling](design-docs/heapprofd-sampling.md)
    - [Life of a tracing session](design-docs/life-of-a-tracing-session.md)
    - [Perfetto CI](design-docs/continuous-integration.md)
    - [ProtoZero](design-docs/protozero.md)
    - [Security model](design-docs/security-model.md)
    - [Statsd Checkpoint Atoms](design-docs/checkpoint-atoms.md)

  - [Reference](#)

    - [Trace Config proto](reference/trace-config-proto.autogen)
    - [Trace Packet proto](reference/trace-packet-proto.autogen)
    - [perfetto cmdline](reference/perfetto-cli.md)
    - [heap_profile cmdline](reference/heap_profile-cli.md)
    - [Synthetic TrackEvent](reference/synthetic-track-event.md)
    - [Android Version Notes](reference/android-version-notes.md)
    - [Stats table](analysis/sql-stats.autogen)
    - [PerfettoSQL Standard Library](analysis/stdlib-docs.autogen)
    - [PerfettoSQL Syntax](analysis/perfetto-sql-syntax.md)
    - [PerfettoSQL Prelude tables](analysis/sql-tables.autogen)
    - [PerfettoSQL Built-ins](analysis/builtin.md)
    - [Trace-based metrics](analysis/metrics.md)

  - [Contributing](#)
    - [Getting started](contributing/getting-started.md)
    - [Build instructions](contributing/build-instructions.md)
    - [Running tests](contributing/testing.md)
    - [UI plugins](contributing/ui-plugins.md)
    - [UI development hints](contributing/ui-development.md)
    - [Embedding Perfetto](contributing/embedding.md)
    - [Releasing the SDK](contributing/sdk-releasing.md)
    - [Chrome branches](contributing/chrome-branches.md)
    - [Common tasks](contributing/common-tasks.md)
