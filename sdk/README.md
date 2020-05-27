# Perfetto SDK

This directory contains the amalgamated [Perfetto
SDK](../docs/instrumentation/tracing-sdk.md) and [some
examples](examples/README.md). You can use the SDK to instrument your C++
application with track events to give more context in developing, debugging
and performance analysis.

Note that the SDK is only available in release branches, not the master branch,
so if you find this directory is empty, first check out a release tag like this:

```bash
git checkout tags/v4.0 -b v4.0
```
