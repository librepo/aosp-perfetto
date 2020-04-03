# Trace analysis

Trace analysis refers to a set of features built into the Perfetto trace
processor and Perfetto UI which add context to events in a trace. There are
three features which currently part of this project:

- Adding descriptions of slices
  - From the name of slices and their parents, we try and provide high-level
    context about what the slice means
- Annotating the trace with new events
  - We create new higher-level events from low-level events in the trace
- Alerts
  - We draw the user's attention to anomalies or interesting parts of the trace
    in the trace

## Adding descriptions to slices

### Background

Descriptions allow more context to be added to a slice in a trace. This can
include information like the source of a slice, why a slice is important and
links to documentation where the viewer can learn more about the slice. In
essence, descriptions act as if an expert was telling the user what the slice
means.

For example, consider the `inflate` slice which occurs during view inflation in
Android. We can add the following description and link: **Description**:
Constructing a View hierarchy from pre-processed XML via LayoutInflater#layout.
This includes constructing all of the View objects in the hierarchy, and
applying styled attributes. **Link**: [LayoutInflater | Android
Developers][https://developer.android.com/reference/android/view/layoutinflater#inflate(int,%20android.view.viewgroup)]

### If you’re looking to add a new slice

Adding a new event just requires a self-contained change to the `DescribeSlice`
function. The inputs are the table containing all the slices from the trace and
the id of the slice which an embedder (e.g. the UI) is requesting a description
for. The output is a `SliceDescription` which is simply a
`pair<description, doc link>`.

Currently, all implemented descriptions are based on only the name of the slice
itself. However, it is straightforward to extend this to also consider the
ancestor slices and other similar properties of the slice and we plan on doing
this in the future.

### If you’re looking to use descriptions as an embedder

The `DescribeSlice` function is exposed to SQL through the `describe_slice`
table. This table has the following schema:

| Name        | Type   | Meaning                                                                      |
| :---------- | ------ | ---------------------------------------------------------------------------- |
| description | string | Provides the description for the given slice                                 |
| doc_link    | string | Provides a hyperlink to documentation which gives more context for the slice |

The table also has a hidden column `slice_id` which need to be set equal to the
id of the slice that you want to obtain the description from. For example, to
get the description and doc link for slice with id `5`:

```sqlite
select description, doc_link
from describe_slice
where slice_id = 5
```

You can also _join_ the `describe_slice` table with the slice table to obtain
descriptions for more than one slice. For example, to get the ts, duration and
description for all `measure` slices:

```sqlite
select ts, dur, description
from slice s
join desribe_slice d on s.id = d.slice_id
where name = 'measure'
```

## Annotating the trace with new events

### Background

The annotations feature allows creation of new events (i.e. slices and counters)
from the data in the trace. These events can then be displayed in the UI on
tracks as if they were part of the trace itself.

This feature is useful as often the data in the trace is very low-level. While
this low level information is important to expose for experts to perform deep
debugging, often the user is looking to get a high level overview without
needing to piece together events from multiple places in the trace.

For example, an app startup in Android spans multiple components including
`ActivityManager`, `system_server` and the newly created app process derived
from `zygote`. Most users do not need startup broken down to this level of
detail; instead they are simply interested in a single slice spanning the whole
startup duration.

The annotations feature is tied very closely to [metrics platform](metrics.md);
This is because the unsummarised events which are used in metrics are often also
the events we want to display in the UI. From previous example, by inspecting
the startup metric, we can see that it creates the exact `launching` slice we
want to display in the UI.

The other benefit of aligning the two is that changes in metrics are
automatically kept in sync with what the user sees in the UI - if where we
changed the point where we measured the beginning of app startup in the metric,
this would automatically be reflected in the change in the start of the slice in
the UI.

### If you’re looking to add annotations (to a new or existing metric)

As annotations depend on the metrics platform, the initial steps are same as
that of developing a metric. In summary:

- Create a new proto message for your metric and add it to the `TraceMetrics`
  proto
- Write a new SQL metric file in the [metrics]() folder. Good examples to follow
  are [ion]() and [startup]() metrics

**Note**: The [docs for the metrics platform]() go into more detail and explain
how to name all the files to ensure trace processor correctly picks up the newly
added files.

**Note**: the metric can be just an empty proto message during prototyping or if
you think that no summarisation is necessary. However, generally if an event is
important enough to display in the UI, it should also be tracked in the lab as
metric.

To extend a metric with annotations, a new table or view with the name
`<metric name>_annotations` needs to be created. For example, for the
[`android_startup`]() metric, we create a view named
`android_startup_annotations`.

The schema of this table/view is as follows:

| Name         | Type     | Presence                                         | Meaning                                       |
| :----------- | -------- | ------------------------------------------------ | --------------------------------------------- |
| `track_type` | `string` | Mandatory                                        | 'slice' for slices, 'counter' for counters    |
| `track_name` | `string` | Mandatory                                        | Name of the track to display in the UI        |
| `ts`         | `int64`  | Mandatory                                        | The timestamp of the event (slice or counter) |
| `dur`        | `int64`  | Mandatory for slice, null or absent for counters | The duration of the slice                     |
| `slice_name` | `string` | Mandatory for slice, null or absent for counters | The name of the slice                         |
| `value`      | `double` | Mandatory for counter, null or absent for slice  | The value of the counter                      |

**Note:** `track_name` acts as the track identifier i.e. all events with the
same `track_name` are placed onto the same track.

Currently, there are a few limitations to what can be displayed with
annotations:

- We do not support nesting in slices. We plan to extend to this usecase once we
  have a concrete usecase.
- Tracks are always in the global scope. We plan to extend this to threads and
  processes in the near future with additional contexts added as necessary.
- We do not currently support instant events in the UI but this will be
  implemented in the near future. In trace processor, instants are always `0`
  duration slices with special rendering on the UI side.
- We don’t currently have a way to tie newly added events back to the source
  events in the trace which were used to generate them. This is not currently a
  priority but something we may add in the future.

### If you’re looking to use annotations as an embedder

As annotations are tied to the metrics platform, the `ComputeMetrics` function
in the trace processor API should be called with the appropriate metrics. This
will create the `<metric_name>_annotations` table/view which can then be queried
using the `ExectueQuery` function.

**Note**: We plan at some point to have an API which does not create and return
the full metrics proto but instead just executes the queries in the metric.

## Alerts

### Background

Alerts are used to draw the attention of the user to interesting parts of the
trace; this are usually warnings or errors about anomalies which occured in the
trace.

### Current status

Currently, alerts are not implemented in the trace processor but the annotations
feature was designed with them in mind. We plan on adding another column
`alert_type` (name to be finalized) to the annotations table which can have the
value `warning`, `error` or `null`. Depending on this value, the Perfetto UI
will flag these events to the user.

**Note**: we do not plan on supporting case where alerts need to be added to
existing events. Instead, new events should be created using annotations and
alerts added on these instead; this is because editing existing data in trace
processor is hard whereas adding extra data is much easier.
