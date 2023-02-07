# Frequently Asked Questions

## How do I open trace in UI from command line?
When collecting traces from the command line, a convenient way to open traces
is to use the [open_trace_in_ui script](/tools/open_trace_in_ui).

This can be used as follows:
```sh
curl -OL https://github.com/google/perfetto/raw/master/tools/open_trace_in_ui
chmod +x open_trace_in_ui
./open_trace_in_ui -i /path/to/trace
```

If you already have a Perfetto checkout, the first two steps can be skipped.
From the Perfetto root, run:
```sh
tools/open_trace_in_ui -i /path/to/trace
```

## How can I use Perfetto tooling without instrumenting my program?
A common problem is that users want to use Perfetto analysis and visulazation
tooling but they don't want to instrument their program. This can be because
Perfetto is not a good fit for their use-case or because they may already have
an existing tracing system.

The recommended approach for this is to emit Perfetto's native TrackEvent proto
format. A reference guide for this is available [here]().
