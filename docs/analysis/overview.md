# Overview

## Introduction
Trace analysis is the process of programatically extracting and summarizing the
data from a trace. Perfetto traces are optimized for being very efficient to
write which, unfortunately, makes them very difficult to read and parse.

For this reason, the Perfetto team has built a suite of trace analysis libraries
which abstract away

WARNING: the Perfetto team *strongly* discurouages parsing Perfetto trace files
directly. While the structure of the protos is generally stable, the semantics
change frequently.

