# Trace Analysis
*This page provides a birds-eye view of trace analysis with Perfetto. The goal
is to guide users to orient users who are looking to extract information from
Perfetto traces.*

Trace analysis is the process of programatically extracting and summarizing the
data from a trace. Perfetto traces are optimized for being very efficient to
write which, unfortunately, makes them very difficult to read and parse.

For this reason, the Perfetto team has built a suite of trace analysis libraries
and utilities which abstract away the complexity of the Perfetto trace format
and make it easy to query traces.

**Trace Processor** is a high performance C++ library provides a set of APIs
for parsing, querying and summarizing traces.

**Trace Processor Shell** is a command line shell which wraps the C++ library 
and provides a REPL interface for querying traces.

**Trace Processor Python API** is a set of Python bindings around the C++
library which allows querying traces in Python and integrates tightly with
Pandas.

**Batch Trace Processor** is a Python library for querying O(100s) of traces in
parallel.

**Traceconv** is a command line utility for converting Perfetto traces to
legacy trace formats and printing Perfetto traces to human readable text.

Underpinning all these tools is a query language called **PerfettoSQL**.

NOTE: the Perfetto team *strongly* discurouages parsing Perfetto trace files
directly. While the structure of the Perfetto protos are generally stable, the
semantics can (and do) change in backwards incompatible ways.
