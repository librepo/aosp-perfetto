# What is Perfetto?

_This page introduces Perfetto, explains why you might want to use it and orient
people to know which parts of Perfetto are relevant to them_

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

## Why would I use Perfetto?

Perfetto is extremely flexible so there are countless ways to use it including
many which have not even been thought of.

Broadly speaking though, uses fall into a few archetypes:

**App tracing and profiling**

**OS/system tracing and profiling**

**Visualization of arbitrary time-based data**

Perfetto's analysis and visualziation tooling can be used independently of
recording stack. If data has a time component, the Perfetto UI is a good fit for
visualizing it.

## What is Perfetto **not** good at?

- Lowest overhead tracing
- OS level trace recording on Windows/Mac

## Where do I learn more?

As above, where you go depends on what you are looking to get out of Perfetto

## How do I get help or report bugs?

For bugs affecting Android or the tracing internals:

- Googlers: use the internal bug tracker go/perfetto-bugs
- Non-Googlers: use GitHub issues.
