# How do I start using Perfetto?

Strongly recommended to read "What is Tracing?" if you are new to the world of
tracing and/or performance analysis.

- Perfetto is a complex project
- lot of pieces
- Can be difficult to understand what to use
- Can be difficult to understand which parts matter to you
- This page aims to help with that
- Depending on your usecase, it will orient you in the documentaiton and point
  out the best path to naviagate through it.

- Android app developers
- Android platform developers
- Chromium developers
- Linux kernel developers
- C/C++ developers (non-Android)
- Anyone with debugging data to analyse/visualize
- Anyone not listed above

## Android App Developer

Perfetto is the default tracing system for Android and as-such is the de-facto
recommended way to analyse functional and performance issues on Android. For app
developers, the following parts of Perfetto might be interesting:

1. Fully-integrated tracing system

Perfetto traces allows you to answer questions like:

1. When a functional issue happens, what code was my app running at the time?
2. Why is my app using a lot of CPU?
3. Which parts of my app are using a lot of memory?
4. When I call X system API, why was it slow?
5. Why is my app using so much CPU when the user takes this action?

Perfetto is the default tracing system on Android and thus is the best way to
understand the behaviour of your app and how it interacts with the system.

You might already be using Perfetto via one of the app-focused tools which use
Perfetto under the hood:

1. Android Studio Profiler
2. Macrobenchmark Libraries
3. Android ProfileManager API

These are wrappers around Perfetto trace tooling to make it more well integrated
for app developers. However, these wrappers usually only expose one facet of
Perfetto or simplify it to make it easier for developers getting started.
Perfetto as a whole is signifcantly more flexible and powerful than any one of
these tools.

### Tutorials

The Perfetto docs contain various tutorials on how to TODO

#### Collect, visualize and analyse traces

System traces

You might want this if you are able to reproduce a problem locally and you are
trying to understand what is happening on the device. Or if you just want to get
a practical guide of how Perfetto tracing works on Android end to end.

#### Add tracing annotations to code

For an app with no instrumentation, Perfetto traces will only contain tracing of
platform code not any of your app code. This is because Perfetto does not know
about the execution of your app: we need annotations to your app code to add
data to the trace. Think of this a bit like logging statements just with more
structure.

The `android.os.Trace` platform APIs allow for adding this annotation to your
code. This is explained by TODO.

#### Programatically query the contents of traces

Create Python scripts to automatically extract trace-based metrics from traces
collected locally, in the lab or from the field (e.g. through ProfileManager).

As well as guides on how to use Perfetto, we also host docs on vertical
"case-studies" which take you step-by-step through debugging common problems
faced by Android Developers. These guides are designed more to help you solve
that problem and not on how to use Perfetto in general: they may also make
signifcant use of non-Perfetto based tools or commands where appropriate

#### Analysis and visualization of non-Perfetto debugging data

- simpleperf
- logcat
- bugreports

### Case Studies

#### Debugging memory use

This guides explains how you might want to debug cases where your app is either
using a lot of memory or is allocating/freeing a lot of memory back to back
(causing jank, GCs etc). It walks you through understanding all the things which
make up "memory use" on Android.

## Android Platform Developer

If you are a developer working on Android platform code (i.e. the code of the
Android OS itsef), Perfetto can be used to answer all sorts of questions:

1. Why is the runtime of an API I own take longer than I expect?
2. Why is my component buggy when it's called in this niche usecase?
3. When I make a call to my dependency, why is it slow?
4. Why is my system using so much memory?
5. How can I reduce the CPU usage of my component?

Perfetto is the default tracing system on Android and thus is the best way to
understand the behaviour of the whole Android operating system.

Inside Google, Perfetto is deeply integrated with Android's
[lab testing](http://go/crystalball) and
[field telemetry](http://go/perfetto-project) systems (prior links will only
work for Googlers). Many OEMs also have projects to collect Perfetto traces in
various scenarios: pelase consult your internal company documentation for
details on this.

### Tutorials

The Perfetto docs contain various tutorials on how to TODO

#### Collect, visualize and analyse traces

#### Add tracing annotations to code

The `android.os.Trace` platform APIs allow for adding this annotation to your
code. This is explained by TODO.

#### Programatically query the contents of traces

Create Python scripts to automatically extract trace-based metrics from traces
collected locally, in the lab or from the field.

### Case Studies

As well as guides on how to use Perfetto, we also host docs on vertical
"case-studies" which take you step-by-step through debugging common problems
faced by Android Developers. These guides are designed more to help you solve
that problem and not on how to use Perfetto in general: they may also make
signifcant use of non-Perfetto based tools or commands where appropriate

#### Debugging memory use

This guides explains how you might want to debug cases where your app is either
using a lot of memory or is allocating/freeing a lot of memory back to back
(causing jank, GCs etc). It walks you through understanding all the things which
make up "memory use" on Android.

## Chromium Developers

Perfetto is the default tracing system for the Chrome browser and the ChromeOS
operating system. Chrome has signifcant separate documentation for instrumenting
and collecting tracing on Chrome so our documentation does not go into too much
detail on this.

[this page](https://calendar.perfplanet.com/2023/digging-chrome-traces-introduction-example/)
for an end-to-end guide of tracing on Chrome.

### Tutorials

#### Collecting traces

See [TODO](#) for how you can use the Perfetto UI to collect traces with Chrome
and consult

## Linux Kernel Developer

Perfetto has deep integration with the Linux kernel:

- A daemon to convert ->

### Tutorials

The Perfetto docs contain various tutorials on how to TODO

#### Collect, visualize and analyse traces

#### Add tracing annotations to code

The `android.os.Trace` platform APIs allow for adding this annotation to your
code. This is explained by TODO.

#### Programatically query the contents of traces

Create Python scripts to automatically extract trace-based metrics from traces
collected locally, in the lab or from the field.

## C/C++ Developer (non-Android)

### Tutorials

The Perfetto docs contain various tutorials on how to TODO

#### Collect, visualize and analyse in-app traces

#### Add tracing annotations to code

The `android.os.Trace` platform APIs allow for adding this annotation to your
code. This is explained by TODO.

## Anyone with debugging data to analyse/visualize

### Tutorials

The Perfetto docs contain various tutorials on how to TODO

#### Analyze well-known, non-Perfetto tracing formats

#### Converting custom traces to Perfetto

## Anyone not listed above

