# Track events (Tracing SDK)

Track events are part of the [Perfetto Tracing SDK](tracing-sdk.md).

*Track events* are application specific, time bounded events recorded into a
*trace* while the application is running. Track events are always associated
with a *track*, which is a timeline of monotonically increasing time. A track
corresponds to an independent sequence of execution, such as a single thread
in a process.

![Track events shown in the Perfetto UI](
  /docs/images/track-events.png "Track events in the Perfetto UI")

See the [Getting started](/docs/instrumentation/tracing-sdk#getting-started)
section of the Tracing SDK page for instructions on how to check out and
build the SDK.

TIP: The code from these examples is also available [in the
repository](/examples/sdk/README.md).

There are a few main types of track events:

- **Slices**, which represent nested, time bounded operations. For example,
    a slice could cover the time period from when a function begins executing
    to when it returns, the time spent loading a file from the network or the
    time to complete a user journey.

- **Counters**, which are snapshots of time-varying numeric values. For
    example, a track event can record instantaneous the memory usage of a
    process during its execution.

- **Flows**, which are used to connect related slices that span different
    tracks together. For example, if an image file is first loaded from
    the network and then decoded on a thread pool, a flow event can be used to
    highlight its path through the system. (Not fully implemented yet).

The [Perfetto UI](https://ui.perfetto.dev) has built in support for track
events, which provides a useful way to quickly visualize the internal
processing of an app. For example, the [Chrome
browser](https://www.chromium.org/developers/how-tos/trace-event-profiling-tool)
is deeply instrumented with track events to assist in debugging, development
and performance analysis.

To start using track events, first define the set of categories that your events
will fall into. Each category can be separately enabled or disabled for tracing
(see [Category configuration](#category-configuration)).

Add the list of categories into a header file (e.g.,
`my_app_tracing_categories.h`) like this:

```C++
#include <perfetto.h>

PERFETTO_DEFINE_CATEGORIES(
    perfetto::Category("rendering")
        .SetDescription("Events from the graphics subsystem"),
    perfetto::Category("network")
        .SetDescription("Network upload and download statistics"));
```

Then, declare static storage for the categories in a cc file (e.g.,
`my_app_tracing_categories.cc`):

```C++
#include "my_app_tracing_categories.h"

PERFETTO_TRACK_EVENT_STATIC_STORAGE();
```

Finally, initialize track events after the client library is brought up:

```C++
int main(int argv, char** argc) {
  ...
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();  // Add this.
}
```

Now you can add track events to existing functions like this:

```C++
#include "my_app_tracing_categories.h"

void DrawPlayer() {
  TRACE_EVENT("rendering", "DrawPlayer");  // Begin "DrawPlayer" slice.
  ...
  // End "DrawPlayer" slice.
}
```

This type of trace event is scoped, under the hood it uses C++ [RAII]. The
event will cover the time from when the `TRACE_EVENT` annotation is encountered
to the end of the block (in the example above, until the function returns).

For events that don't follow function scoping, use `TRACE_EVENT_BEGIN` and
`TRACE_EVENT_END`:

```C++
void LoadGame() {
  DisplayLoadingScreen();

  TRACE_EVENT_BEGIN("io", "Loading");  // Begin "Loading" slice.
  LoadCollectibles();
  LoadVehicles();
  LoadPlayers();
  TRACE_EVENT_END("io");               // End "Loading" slice.

  StartGame();
}
```

Note that you don't need to give a name for `TRACE_EVENT_END`, since it
automatically closes the most recent event that began on the same thread. In
other words, all events on a given thread share the same stack. This means
that it's not recommended to have a matching pair of `TRACE_EVENT_BEGIN` and
`TRACE_EVENT_END` markers in separate functions, since an unrelated event
might terminate the original event unexpectedly; for events that cross
function boundaries it's usually best to emit them on a [separate
track](#tracks).

## Arguments

You can also supply an arbitrary number of arguments as key-value pairs.
Each argument can either be:
- untyped (also known as "debug annotation"), with a key being an arbitrary
  C-style constant string and with the value being serialised in a JSON-like
  data format. The value is represented on the proto level by 
  `perfetto.protos.DebugAnnotation` proto and filled through the 
  `perfetto::TracedValue` API.
- typed, with a key being a field of `perfetto::protos::pbzero::TrackEvent`
  (or one of its extensions) and the value corresponding to type of this field
  (i.e. specific proto message). The value can be filled through
  the `perfetto::TracedProto<perfetto::protos::pbzero::MyMessageType>` API.

Untyped arguments are easier to add, but typed arguments provide better
long-term stability guarantees and protection against accidental changes.
Untyped arguments are recommended for debugging workflows, while typed arguments
are recommended for automated processing (for use with scripts and pipelines
and/or privacy filtering). 

```C++
// A single untyped argument.
int player_number = 1;
TRACE_EVENT("rendering", "DrawPlayer", "player_number", player_number);

// A single typed argument.
LogMessage log_message;

using perfetto::protos::pbzero::TrackEvent;
TRACE_EVENT("log", "OnError", TrackEvent::kLogMessage, log_message);
```

Any class can be passed as a value provided that it defines an appropriate
serialisation method: 
- `WriteIntoTrace(perfetto::TracedValue)` for enabling
the class to be written as an untyped argument; or
- `WriteIntoTrace(perfetto::TracedProto<perfetto::protos::pbzero::MessageType>)`
for both typed and untyped support. 

For more complex needs (e.g. if you want to write some arguments conditionally),
an EventContext lambda can be used:

```C++
TRACE_EVENT("category", "MyEvent", [&](perfetto::EventContext& ctx) {
  ctx.AddDebugAnnotation("key", "value");
  
  ctx.event()->set_foo()->set_bar()->set_value(24);
});
```

See [below](#track-event-arguments) for more details and examples.

Now that you have instrumented your app with track events, you are ready to
start [recording traces](tracing-sdk.md#recording).

## Category configuration

All track events are assigned to one more trace categories. For example:

```C++
TRACE_EVENT("rendering", ...);  // Event in the "rendering" category.
```

By default, all non-debug and non-slow track event categories are enabled for
tracing. *Debug* and *slow* categories are categories with special tags:

  - `"debug"` categories can give more verbose debugging output for a particular
    subsystem.
  - `"slow"` categories record enough data that they can affect the interactive
    performance of your app.

Category tags can be can be defined like this:

```C++
perfetto::Category("rendering.debug")
    .SetDescription("Debug events from the graphics subsystem")
    .SetTags("debug", "my_custom_tag")
```

A single trace event can also belong to multiple categories:

```C++
// Event in the "rendering" and "benchmark" categories.
TRACE_EVENT("rendering,benchmark", ...);
```

A corresponding category group entry must be added to the category registry:

```C++
perfetto::Category::Group("rendering,benchmark")
```

It's also possible to efficiently query whether a given category is enabled
for tracing:

```C++
if (TRACE_EVENT_CATEGORY_ENABLED("rendering")) {
  // ...
}
```

The `TrackEventConfig` field in Perfetto's `TraceConfig` can be used to
select which categories are enabled for tracing:

```protobuf
message TrackEventConfig {
  // Each list item is a glob. Each category is matched against the lists
  // as explained below.
  repeated string disabled_categories = 1;  // Default: []
  repeated string enabled_categories = 2;   // Default: []
  repeated string disabled_tags = 3;        // Default: [“slow”, “debug”]
  repeated string enabled_tags = 4;         // Default: []
}
```

To determine if a category is enabled, it is checked against the filters in the
following order:

1. Exact matches in enabled categories.
2. Exact matches in enabled tags.
3. Exact matches in disabled categories.
4. Exact matches in disabled tags.
5. Pattern matches in enabled categories.
6. Pattern matches in enabled tags.
7. Pattern matches in disabled categories.
8. Pattern matches in disabled tags.

If none of the steps produced a match, the category is enabled by default. In
other words, every category is implicitly enabled unless specifically disabled.
For example:

| Setting                         | Needed configuration                         |
| ------------------------------- | -------------------------------------------- |
| Enable just specific categories | `enabled_categories = [“foo”, “bar”, “baz”]` |
|                                 | `disabled_categories = [“*”]`                |
| Enable all non-slow categories  | (Happens by default.)                        |
| Enable specific tags            | `disabled_tags = [“*”]`                      |
|                                 | `enabled_tags = [“foo”, “bar”]`              |

## Dynamic and test-only categories

Ideally all trace categories should be defined at compile time as shown
above, as this ensures trace points will have minimal runtime and binary size
overhead. However, in some cases trace categories can only be determined at
runtime (e.g., they come from instrumentation in a dynamically loaded JavaScript
running in a WebView or in a NodeJS engine). These can be used by trace points
as follows:

```C++
perfetto::DynamicCategory dynamic_category{"nodejs.something"};
TRACE_EVENT(dynamic_category, "SomeEvent", ...);
```

TIP: It's also possible to use dynamic event names by passing `nullptr` as
    the name and filling in the `TrackEvent::name` field manually.

Some trace categories are only useful for testing, and they should not make
it into a production binary. These types of categories can be defined with a
list of prefix strings:

```C++
PERFETTO_DEFINE_TEST_CATEGORY_PREFIXES(
   "test",      // Applies to test.*
   "dontship"   // Applies to dontship.*.
);
```

## Performance

Perfetto's trace points are designed to have minimal overhead when tracing is
disabled while providing high throughput for data intensive tracing use
cases. While exact timings will depend on your system, there is a
[microbenchmark](/src/tracing/api_benchmark.cc) which gives some ballpark
figures:

| Scenario | Runtime on Pixel 3 XL | Runtime on ThinkStation P920 |
| -------- | --------------------- | ---------------------------- |
| `TRACE_EVENT(...)` (disabled)              | 2 ns   | 1 ns   |
| `TRACE_EVENT("cat", "name")`               | 285 ns | 630 ns |
| `TRACE_EVENT("cat", "name", <lambda>)`     | 304 ns | 663 ns |
| `TRACE_EVENT("cat", "name", "key", value)` | 354 ns | 664 ns |
| `DataSource::Trace(<lambda>)` (disabled)   | 2 ns   | 1 ns   |
| `DataSource::Trace(<lambda>)`              | 133 ns | 58 ns  |

## Advanced topics

### Track event arguments

The following optional arguments can be passed to `TRACE_EVENT` to add extra
information to events:

```C++
TRACE_EVENT("cat", "name"[, track][, timestamp]
    (, "debug_name", debug_value |, TrackEvent::kFieldName, value |, lambda)*
```

#### Timestamp

Each `TRACE_EVENT` macro automatically records and uses the current timestamp.
Sometimes this isn't appropriate (e.g. when emitting a trace event
retroactively).

By default, the timestamp can be customised by passing a `uint64_t` timestamp
value. To support custom timestamp types,
`perfetto::TraceTimestampTraits<MyTimestamp>::ConvertTimestampToTraceTimeNs`
should be defined. See `ConvertTimestampToTraceTimeNs` for more details.

Note: 
The TrackEvent format requires that slices (formed by BEGIN/END events) on a
single track are correctly nested after sorting the events by timestamp. Thus,
in most cases, custom timestamps should be used in conjunction with a dedicated
track, where the client can guarantee that the events are emitted in the right
order.

#### Untyped arguments

Often it's useful to capture some additional information in addition to the
trace event name.  For example, `TRACE_EVENT` macros often cover a particular
function — in that case, it's usually useful to capture some information about
the arguments of this function or, if it's a method, the object.

As described [above](#arguments), to achieve this goal, the `TRACE_EVENT` macro
accepts untyped and typed key-value argument pairs.

Untyped arguments are a more flexible debugging-workflow-friendly option, where
a key can be an arbitrary string: 

```C++
  TRACE_EVENT("category", "Event", "days_since_last_incident", 0);
```

Untyped argument's values are serialised via the `perfetto::TracedValue` API:
each class can define a `WriteIntoTrace(perfetto::TracedValue) const` method,
which will describe how a given object should be serialised into a trace:

```C++
class custom_nullptr_t {
  public:
    void WriteIntoTrace(perfetto::TracedValue ctx) {
      std::move(ctx).WritePointer(nullptr);
    }
};

TRACE_EVENT("category", "Event", "incident", custom_nullptr_t());
```

The `TracedValue` object's methods can be called to write a value, with the
type of the value corresponding to the method. There are two types of
`TracedValue` methods: 
- writing a primitive value: `WriteInt64`, `WriteUInt64`, `WriteDouble`,
  `WriteBoolean`, `WriteString`, `WritePointer`;
- creating an object corresponding to a complex value (`WriteDictionary`,
  `WriteArray`, `WriteProto<pbzero::MessageType`).

`WriteDictionary` and `WriteArray` return `TracedDictionary` and `TracedArray`
objects correspondigly, which can be populated using the
`TracedDictionary::Add(key, value)` and `TracedArray::Append(value)` methods:

```C++
class City {
 public:
   void WriteIntoTrace(perfetto::TracedValue ctx) const {
     perfetto::TracedDictionary dict = std::move(ctx).WriteDictionary();
     dict.Add("population", population_);
   }

 private:
   uint64_t population_;
};

City city;
TRACE_EVENT("category", "Event", "city", city);
```

`TracedDictionary::Add` and `TracedArray::Append` also use the `WriteIntoTrace`
mechanism, which allows serialisation of objects of an arbitrary complex
structure:

```C++
class Country {
 public:
   void WriteIntoTrace(perfetto::TracedValue ctx) const {
     perfetto::TracedDictionary dict = std::move(ctx).WriteDictionary();
     dict.Add("capital", capital);
     dict.Add("cities", cities);
   }

 private:
   City capital_;
   std::vector<City> cities_;
};
```

Note that in this example, Perfetto will automatically detect that `cities_` are
iterable (and that there is no explicitly defined `WriteIntoTrace` serialisation
method) and will create a new TracedArray and serialise objects in `cities_` as
items of this array.

In some cases, creating a dedicated class with a `WriteIntoTrace` method is
impractical. In that case, a lambda taking `TracedValue` (or
`TracedDictionary`/`TracedArray`, as they are implicitly constructible from
`TracedValue`) can be used instead:

```C++
TRACE_EVENT("category", "Event", "array", [&](perfetto::TracedValue ctx) {
  perfetto::TracedArray array = std::move(ctx).WriteArray();
  array.Append(1);
  array.Append(2);
});
```

Perfetto provides TracedValue support for a few well-known classes out of the
box (in particular, C-style pointers and `std::unique_ptr`) and projects like
Chromium implement support for key primitives as well, which can ensure that an
arbitrary object can be passed as a value to `TRACE_EVENT` macro /
`TracedDictionary::Add` / `TracedArray::Append` with a high degree of
probability.

#### Typed arguments

Typed arguments provide a way to capture information with fixed schema, which
is useful for privacy filtering or other automated data processing. The schema
is defined by a proto message (which can either be defined in
`protos/perfetto/trace` or in [a separate
repo](/docs/design-docs/extensions.md)), which should be added to the
`TrackEvent` message as a field (either directly in Perfetto repo or as an
extension).

The key for a typed argument is the field of the message you want to populate
(`TrackEvent` or its extension for `TRACE_EVENT`, `MessageType` when writing
nested arguments via `TracedProto<MessageType>`): each protozero class has a
static `kFieldName` member for each field, which can be used as a key. 

```C++
// proto:
// message TrackEvent {
//   ...
//   optional int32 counter = 101;
// }

using perfetto::protos::pbzero::TrackEvent;
TRACE_EVENT("category", "Event", TrackEvent::kCounter, 42);
```

The value is serialised using the
`perfetto::TracedProto<perfetto::protos::pbzero::MessageType>` API: as with
untyped arguments, if a class defines a
`WriteIntoTrace(perfetto::TracedProto<MessageType>) const` method, it can be
passed as a value. The MessageType of the TracedProto, however, should match
the type of the field you are trying to write a message to.

`TracedProto` provides two ways to fill it:
- `Set` (for non-repeated fields) and `AppendValue` / `AppendFrom` (for repeated
  fields) provide a way to fill a field by passing already-familiar key-value
  pairs.
- or by directly accessing the underlying proto via `operator ->`. 

```
message Source {
  optional int32 id = 1;
}

message LogMessage {
  optional string message = 1;

  optional Source source = 2;
}

message TrackEvent {
  ...;

  optional LogMessage log_message = 101;
}
```

```C++

class Source {
 public:
  using TraceProto = perfetto::protos::pbzero::Source;
  void WriteIntoTrace(perfetto::TracedProto<TraceProto> proto) const {
    proto->set_id(id_);
  }
}

class LogMessage {
 public:
  using TraceProto = perfetto::protos::pbzero::LogMessage;
  void WriteIntoTrace(perfetto::TracedProto<TraceProto> ctx) const {
    ctx->set_message(message_);
    ctx.Set(TraceProto::kSource, source_);
  }

 private:
  std::string message_;
  Source* source_;
};

using perfetto::protos::pbzero::TrackEvent;
TRACE_EVENT("category", "Event", TrackEvent::kLogMessage, LogMessage(...));
```

#### Typed / untyped argument integration

Both typed and untyped arguments heavily rely on classes defining
`WriteIntoTrace` methods. To ensure that a given class doesn't have to define
both `WriteIntoTrace(perfetto::TracedValue)` and
`WriteIntoTrace(perfetto::TracedProto<...>)` methods, both typed values can be
written into untyped contexts and vice versa.

`TracedValue::WriteProto<MessageType>` provides an explicit way to write a typed
also automatically be serialised into an untyped one (including `TRACE_EVENT`'s
implicitly constructed from a `TracedValue`, which means that in the vast
majority of cases all classes which can be serialised into a typed context, can
untyped arguments, `TracedDictionary::Add` and `TracedArray::Append`).
value into an untyped context. However, a `TracedProto<MessageType>` can also be

Using the classes from the example above, the following is supported:
```C++

class LogMessageStorage {
  void WriteIntoTrace(perfetto::TracedValue ctx) const {
    perfetto::TracedDictionary dict = std::move(ctx);
    // OK: std::vector can be serialised as a TracedArray and LogMessages can
    // be serialised as its items due to the implicit TracedValue -> TracedProto
    // conversion.
    dict.Add("messages", messages_);
  }

 private:
  std::vector<LogMessage> messages_;
};

// OK: LogMessage() has WriteIntoTrace(TracedProto<...>) support, which means
// that it also can be written into a typed value.
TRACE_EVENT("category", "Event", "custom_log_message", LogMessage(...));
```

Untyped messages can be serialised into a typed message by adding `repeated
DebugAnnotation debug_annotations;` field to the typed message, which will allow
the `TracedProto<...>::AddDebugAnnotations` API to be used:

```C++
// proto:
message TypedFoo {
  // ...

  repeated DebugAnnotations debug_annotations = 99;
}

// .cc:
class Foo {
 public:
   using Proto=perfetto::protos::pbzero::TypedFoo;
   void WriteIntoTrace(perfetto::TracedProto<Proto> proto) const {
     // ...

     perfetto::TracedDictionary dict = std::move(proto).AddDebugAnnotations();
     dict.Add("debug_key", "debug_value");
   }
};

#### TraceFormatTraits

In some cases, it's not possible to define a `WriteIntoTrace` method: for
example, for enum classes or classes defined outside of code you control (e.g.
`std::bitset`).

In that case, a `WriteIntoTrace` method can be defined as a static method
inside the `perfetto::TraceFormatTraits<>` specialisation (note that this
specialisation has to be in the global `perfetto` namespace):

NOTE: the type in the template specialisation should not contain `const` or
reference qualifiers as serialisation overload resolution always checks the
basic type.

```C++

namespace my_app {
enum class Boolean {
  kFalse,
  kTrue
};
}

namespace perfetto {
template <>
struct TraceFormatTraits<my_app::Boolean> {
  static void WriteIntoTrace(TracedValue context, my_app::Boolean value) {
    std::move(context).WriteBoolean(value == my_app::Boolean::kTrue);
  }
};
}

```

#### Common pitfalls

The features above are powered by C++ templates, which give us the necessary
lexibility to make all of this possible and give us really hard-to-parse error
messages when something goes wrong. There are a few `static_assert`s within
Perfetto which should provide some context around the likely failure. Here is
a list of things of common bugs to watch out for:

- Lack of WriteIntoTrace support. The most common failure reason is trying to
  serialise a class which doesn't have WriteIntoTrace support.  The fix here is
  often straightforward -- an appropriate method needs to be defined. A
  potential complication can occur when tracing a complex object (e.g. a smart
  pointer or a container) - in that case both the smart pointer and inner object
  should have serialisation support.
- Const-correctness. It's strongly recommended to make all WriteIntoTrace
  methods const as otherwise you won't be able to serialise const references
  (and places where you pass const ref instead of a reference can be quite hard
  to spot, especially with functions returning temporary objects).
- Wrong value type or missing `static` TraceFormatTraits.  TraceFormatTraits
  requires a type to be specified twice -- the first time as template
  specialisation, and the second time as the value type -- it's not uncommon to
  provide different values by mistake. Also for the former, the type should not
  contain `const` or reference qualifiers, while for the latter `const ref` is
  strongly encouraged due to reasons outlined in the const-correctness section
  above.

#### EventContext lambda

For additional flexibility instead of providing key-value pairs you can also
pass a lambda taking `perfetto::EventContext&` and populate the underlying
TrackEvent proto directly. Most often this is useful when writing some data into
the proto conditionally or implementing some helpers:

```C++

TRACE_EVENT("category", "Event", [&](perfetto::EventContext& ctx) {
  auto log_message = ctx.event()->set_log_message();
  log_message->set_severity(severity);
  if (severity == ERROR)
    log_message->set_error(error);
});


auto Flow(uint64_t flow_id) -> auto {
  return [flow_id](perfetto::EventContext& ctx) {
    ctx.event()->add_flow_ids(flow_id);
  }
}

TRACE_EVENT("category", "Event", perfetto::Flow(42));
```

### Tracks

Every track event is associated with a track, which specifies the timeline
the event belongs to. In most cases, a track corresponds to a visual
horizontal track in the Perfetto UI like this:

![Track timelines shown in the Perfetto UI](
  /docs/images/track-timeline.png "Track timelines in the Perfetto UI")

Events that describe parallel sequences (e.g., separate
threads) should use separate tracks, while sequential events (e.g., nested
function calls) generally belong on the same track.

Perfetto supports three kinds of tracks:

- `Track` – a basic timeline.

- `ProcessTrack` – a timeline that represents a single process in the system.

- `ThreadTrack` – a timeline that represents a single thread in the system.

Tracks can have a parent track, which is used to group related tracks
together. For example, the parent of a `ThreadTrack` is the `ProcessTrack` of
the process the thread belongs to. By default, tracks are grouped under the
current process's `ProcessTrack`.

A track is identified by a uuid, which must be unique across the entire
recorded trace. To minimize the chances of accidental collisions, the uuids
of child tracks are combined with those of their parents, with each
`ProcessTrack` having a random, per-process uuid.

By default, track events (e.g., `TRACE_EVENT`) use the `ThreadTrack` for the
calling thread. This can be overridden, for example, to mark events that
begin and end on a different thread:

```C++
void OnNewRequest(size_t request_id) {
  // Open a slice when the request came in.
  TRACE_EVENT_BEGIN("category", "HandleRequest", perfetto::Track(request_id));

  // Start a thread to handle the request.
  std::thread worker_thread([=] {
    // ... produce response ...

    // Close the slice for the request now that we finished handling it.
    TRACE_EVENT_END("category", perfetto::Track(request_id));
  });
```
Tracks can also optionally be annotated with metadata:

```C++
auto desc = track.Serialize();
desc.set_name("MyTrack");
perfetto::TrackEvent::SetTrackDescriptor(track, desc);
```

Threads and processes can also be named in a similar way, e.g.:

```C++
auto desc = perfetto::ProcessTrack::Current().Serialize();
desc.mutable_process()->set_process_name("MyProcess");
perfetto::TrackEvent::SetTrackDescriptor(
    perfetto::ProcessTrack::Current(), desc);
```

The metadata remains valid between tracing sessions. To free up data for a
track, call EraseTrackDescriptor:

```C++
perfetto::TrackEvent::EraseTrackDescriptor(track);
```

### Counters

Time-varying numeric data can be recorded with the `TRACE_COUNTER` macro:

```C++
TRACE_COUNTER("category", "MyCounter", 1234.5);
```

This data is displayed as a counter track in the Perfetto UI:

![A counter track shown in the Perfetto UI](
  /docs/images/counter-events.png "A counter track shown in the Perfetto UI")

Both integer and floating point counter values are supported. Counters can
also be annotated with additional information such as units, for example, for
tracking the rendering framerate in terms of frames per second or "fps":

```C++
TRACE_COUNTER("category", perfetto::CounterTrack("Framerate", "fps"), 120);
```

As another example, a memory counter that records bytes but accepts samples
as kilobytes (to reduce trace binary size) can be defined like this:

```C++
perfetto::CounterTrack memory_track = perfetto::CounterTrack("Memory")
    .set_unit("bytes")
    .set_multiplier(1024);
TRACE_COUNTER("category", memory_track, 4 /* = 4096 bytes */);
```

See
[counter_descriptor.proto](
/protos/perfetto/trace/track_event/counter_descriptor.proto) for the full set
of attributes for a counter track.

To record a counter value at a specific point in time (instead of the current
time), you can pass in a custom timestamp:

```C++
// First record the current time and counter value.
uint64_t timestamp = perfetto::TrackEvent::GetTraceTimeNs();
int64_t value = 1234;

// Later, emit a sample at that point in time.
TRACE_COUNTER("category", "MyCounter", timestamp, value);
```

### Interning

Interning can be used to avoid repeating the same constant data (e.g., event
names) throughout the trace. Perfetto automatically performs interning for
most strings passed to `TRACE_EVENT`, but it's also possible to also define
your own types of interned data.

First, define an interning index for your type. It should map to a specific
field of
[interned_data.proto](/protos/perfetto/trace/interned_data/interned_data.proto)
and specify how the interned data is written into that message when seen for
the first time.

```C++
struct MyInternedData
    : public perfetto::TrackEventInternedDataIndex<
        MyInternedData,
        perfetto::protos::pbzero::InternedData::kMyInternedDataFieldNumber,
        const char*> {
  static void Add(perfetto::protos::pbzero::InternedData* interned_data,
                   size_t iid,
                   const char* value) {
    auto my_data = interned_data->add_my_interned_data();
    my_data->set_iid(iid);
    my_data->set_value(value);
  }
};
```

Next, use your interned data in a trace point as shown below. The interned
string will only be emitted the first time the trace point is hit (unless the
trace buffer has wrapped around).

```C++
TRACE_EVENT(
   "category", "Event", [&](perfetto::EventContext ctx) {
     auto my_message = ctx.event()->set_my_message();
     size_t iid = MyInternedData::Get(&ctx, "Repeated data to be interned");
     my_message->set_iid(iid);
   });
```

Note that interned data is strongly typed, i.e., each class of interned data
uses a separate namespace for identifiers.

### Tracing session observers

The session observer interface allows applications to be notified when track
event tracing starts and stops:

```C++
class Observer : public perfetto::TrackEventSessionObserver {
  public:
  ~Observer() override = default;

  void OnSetup(const perfetto::DataSourceBase::SetupArgs&) override {
    // Called when tracing session is configured. Note tracing isn't active yet,
    // so track events emitted here won't be recorded.
  }

  void OnStart(const perfetto::DataSourceBase::StartArgs&) override {
    // Called when a tracing session is started. It is possible to emit track
    // events from this callback.
  }

  void OnStop(const perfetto::DataSourceBase::StopArgs&) override {
    // Called when a tracing session is stopped. It is still possible to emit
    // track events from this callback.
  }
};
```

Note that all methods of the interface are called on an internal Perfetto
thread.

For example, here's how to wait for any tracing session to start:

```C++
class Observer : public perfetto::TrackEventSessionObserver {
 public:
  Observer() { perfetto::TrackEvent::AddSessionObserver(this); }
  ~Observer() { perfetto::TrackEvent::RemoveSessionObserver(this); }

  void OnStart(const perfetto::DataSourceBase::StartArgs&) override {
    std::unique_lock<std::mutex> lock(mutex);
    cv.notify_one();
  }

  void WaitForTracingStart() {
    printf("Waiting for tracing to start...\n");
    std::unique_lock<std::mutex> lock(mutex);
    cv.wait(lock, [] { return perfetto::TrackEvent::IsEnabled(); });
    printf("Tracing started\n");
  }

  std::mutex mutex;
  std::condition_variable cv;
};

Observer observer;
observer.WaitForTracingToStart();
```

[RAII]: https://en.cppreference.com/w/cpp/language/raii
