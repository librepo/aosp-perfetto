# Tracing 101
*This page provides a birds-eye view of performance analysis using Perfetto.
The aim is for to orient even people who have no idea what "tracing" is: by the
end you should be able to walk away with a good understanding of the available
capabilities in Perfetto and how they can be used to improve performance of a
system.*

## Introduction to...
### Performance
Performance analysis is concerned with making software run "better".
The defintion of better varies widely and depends on the situation.
Examples include:
* performing the same work using fewer resources (e.g. CPU, memory,
  network, battery etc.)
* increasing utilisation of available resources
* identifying and eliminating unnecessary work altogether.

Much of the difficulty in improving peformance comes from
understanding the root cause of performance issues. Modern software systems are
very complicated having a lot of components and a web of cross-interactions.
Therefore, techniques which help engineers understand the exectuion of a system
and pinpoint issues are critical.

**Tracing** and **profiling** are two such widely-used techniques. **Perfetto**
is a open-source suite of tools, combining tracing and profiling to give
users powerful insights into their system.

### Tracing
**Tracing** involves collecting highly detailed data about the execution
of a system. A single, continous session of recording is called a trace file
or **trace** for short.

Traces should contain enough detail to fully reconstruct the
timeline of events in the area of interest. Traces often include
low-level kernel events like scheduler context switches, thread wakeups,
syscalls etc. This means that with the "right" trace, reproduction of a
performance bug is not needed as the trace provides all necessary context.

While it's possible to read traces directly like a log file, the level of
detail in traces makes this impractical in all but the simplest cases.
Instead, a combination of **trace analysis** libraries and **trace viewers**
are used. Trace analysis libraries provide a way for users to extract and
summarise trace events in a programmatic manner. Trace viewers visualize
the events in a trace on a timeline which allows users to build a visual
picture of what their system was doing.

#### Logging vs tracing
A good intuition is that logging is to functional testing what
tracing is to performance analysis. Tracing is, in a sense, "structured"
logging: instead of having arbitrary strings which emitted from parts of the
system, tracing reflects the detailed state of a
system in a structured way to allow reconstruction of the timeline
of events.

Moreover, tracing frameworks (like Perfetto) place heavy emphasis
on having minimal overhead. This is essential so that the framework
does not cause disrupt whatever is being measured: modern frameworks
are fast enough that they can measure execution at the nanosecond level
without significantly impacting the speed of the program.

*Small aside: theoretically, tracing frameworks are powerful enough to act as
a logging system as well. However, the utlization of each in practice is
different enough that the two tend to be seprate.*

#### Metrics vs tracing
TODO

### Profiling
**Profiling** involves statistically sampling some usage of a resource by
a system. A single continous session of recording is known as a **profile**.

By far the most common types of profiling are **memory profiling** and **CPU
profiling**.

### Perfetto


## Solving problems with Perfetto
* When to look into callstack sampling
* when memory profiling
* sched latency

## Recording traces

### atrace vs SDK

## Flight recorder tracing

### Field tracing

## Clock sync

## Analysis
* Trace processing
* UI
* httpd mode
* metrics
* Python
