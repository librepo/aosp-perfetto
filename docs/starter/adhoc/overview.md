# Ad-hoc Analysis & Viz

_In this page, you'll TODO_

## Introduction

Often users already have a pre-existing tracing system they are using or
Perfetto's recording or instrumentation stack does not work for their needs.

In these cases, Perfetto's analysis and visualization tooling can be used
completely independently of the recording and instrumentation tools.

Perfetto already has support for a wide varierty of trace formats which are in
general use throughout the industry. And if your format is not natively
supported, we provide guidance on how you can convert your custom tracing format
to be visualized in Perfetto.

## Non-Perfetto formats

Support a wide range of formats in use in performance and tracing ecosystems:

1. Perfetto protobuf format
2. Chrome JSON format
3. Fuchsia tracing format
4. Firefox profiler JSON format
5. Android systrace format
6. Linux ftrace textual format
7. ART method tracing format
8. macOS instruments format
9. Perf textual format
10. Ninja logs format
11. Android logcat textual format
12. Android bugreport zip format

If a format is widely used, we generally prefer directly adding support for it
instead of having an external converter. Reasons are twofold

1. Allows us to better capture the semantics of the tracing format something
   which is often lost during conversion
2. Provides a more seamless experience by not requiring a pre-processing step
   before opening the trace.

## Converting to Perfetto

For formats that Perfetto does not support because they are not in wide use,
it's also possible to convert arbitrary tracing (or even timeline based data) to
Perfetto.
