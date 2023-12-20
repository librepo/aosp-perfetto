# UI plugins
The Perfetto UI can be extended with plugins. These plugins are shipped
part of Perfetto.

## Create a plugin
The guide below explains how to create a plugin for the Perfetto UI.

### Prepare for UI development
First we need to prepare the UI development environment.
You will need to use a MacOS or Linux machine.
Follow the steps below or see the
[Getting Started](./getting-started) guide for more detail.

```sh
git clone https://android.googlesource.com/platform/external/perfetto/
cd perfetto
./tools/install-build-deps --ui
```

### Copy the plugin skeleton
```sh
cp -r ui/src/plugins/com.example.Skeleton ui/src/plugins/<your-plugin-name>
```
Now edit `ui/src/plugins/<your-plugin-name>/index.ts`.
Search for all instances of `SKELETON: <instruction>` in the file and
follow the instructions.

Notes on naming:
- Don't name the directory `XyzPlugin` just `Xyz`.
- The `pluginId` and directory name must match.
- Plugins should be prefixed with the reversed components of a domain
  name you control. For example if `example.com` is your domain your
  plugin should be named `com.example.Foo`.
- Core plugins maintained by the Perfetto team should use
  `dev.perfetto.Foo`.
- Commands should have ids with the pattern `example.com#DoSomething`
- Command's ids should be prefixed with the id of the plugin which
  provides them.
- Commands names should have the form "Verb something something".
  Good: "Pin janky frame timeline tracks"
  Bad: "Tracks are Displayed if Janky"

### Start the dev server
```sh
./ui/run-dev-server
```
Now navigate to [](http://localhost:10000/settings)

### Upload your plugin for review
- Update `ui/src/plugins/<your-plugin-name>/OWNERS` to include your email.
- Follow the [Contributing](./getting-started#contributing)
  instructions to upload your CL to the codereview tool.
- Once uploaded add `hjd@google.com` as a reviewer for your CL.

## Plugin extension points
Plugins can extend a handful of specific places in the UI. The sections
below show these extension points and give examples of how they can be
used.

### Commands
Commands are user issuable shortcuts for actions in the UI.
They can be accessed via the omnibox.

Follow the [create a plugin](#create-a-plugin) to get an initial
skeleton for your plugin.

To add your first command, add a call to `ctx.registerCommand()` in either
your `onActivate()` or `onTraceLoad()` hooks. The recommendation is to register
commands in `onActivate()` by default unless they require something from
`PluginContextTrace` which is not available on `PluginContext`.

The tradeoff is that commands registered in `onTraceLoad()` are only available
while a trace is loaded, whereas commands registered in `onActivate()` are
available all the time the plugin is active.

```typescript
class MyPlugin implements Plugin {
  onActivate(ctx: PluginContext): void {
    ctx.registerCommand(
       {
         id: 'dev.perfetto.ExampleSimpleCommand#LogHelloPlugin',
         name: 'Log "Hello, plugin!"',
         callback: () => console.log('Hello, plugin!'),
       },
    );
  }

  onTraceLoad(ctx: PluginContextTrace): void {
    ctx.registerCommand(
       {
         id: 'dev.perfetto.ExampleSimpleTraceCommand#LogHelloTrace',
         name: 'Log "Hello, trace!"',
         callback: () => console.log('Hello, trace!'),
       },
    );
  }
}
```

Here `id` is a unique string which identifies this command.
The `id` should be prefixed with the plugin id followed by a `#`. All command
`id`s must be unique system-wide.
`name` is a human readable name for the command, which is shown in the command
palette.
Finally `callback()` is the callback which actually performs the
action.

Commands are removed automatically when their context disappears. Commands
registered with the `PluginContext` are removed when the plugin is deactivated,
and commands registered with the `PluginContextTrace` are removed when the trace
is unloaded.

Examples:
- [dev.perfetto.ExampleSimpleCommand](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/plugins/dev.perfetto.ExampleSimpleCommand/index.ts).
- [dev.perfetto.CoreCommands](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/plugins/dev.perfetto.CoreCommands/index.ts).
- [dev.perfetto.ExampleState](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/plugins/dev.perfetto.ExampleState/index.ts).

#### Hotkeys

A default hotkey may be provided when registering a command.

```typescript
ctx.registerCommand({
  id: 'dev.perfetto.ExampleSimpleCommand#LogHelloWorld',
  name: 'Log "Hello, World!"',
  callback: () => console.log('Hello, World!'),
  defaultHotkey: 'Shift+H',
});
```

Even though the hotkey is a string, it's format checked at compile time using 
typescript's [template literal types](https://www.typescriptlang.org/docs/handbook/2/template-literal-types.html).

See [hotkey.ts](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/base/hotkeys.ts)
for more details on how the hotkey syntax works, and for the available keys and
modifiers.

### Tracks

#### Defining Tracks 
Tracks are objects that implement the `Track` interface, and describe to perfetto how to render a track. Defining tracks from scratch is difficult and is currently a moving target and thus is purposely un-documented, so it is strongly recommended to use one of the existing track base classes, which implement the data fetching and rendering for you.

If your track needs to show slices from a given a SQL expression (a very common pattern), extend the `NamedSliceTrack` abstract base class and implement the `getSqlSource()` function, returning a SQL expression that fetches a dataset where each row is a slice and features the following column names:

- `ts`: The timestamp of the start of the slice.
- `dur`: The duration of the slice.
- `id`: A unique ID for the slice.
- `depth`: Integer value defining how deep the slice should be in the stack, 0 being rendered at the top of the track, and increasing numbers being drawn towards the bottom of the track.
- `name`: Text to be rendered on the slice.

As a toy example, the following track implementation describes a slice track that returns all slices from the slice table that begin with the letter 'a'.
```ts
class MySliceTrack extends NamedSliceTrack {
  getSqlSource(): string {
    return `
    SELECT
      ts,
      dur,
      id,
      depth,
      ifnull(name, '') as name
    from slice where name like 'a%';
    `;
  }
}
```

#### Declaring Tracks
> Warning: Tracks are a WIP. This surface should be considered unstable.

Plugins may register tracks with Perfetto using the `PluginContextTrace.registerTrack()` method in their `onTraceLoad` callback:

```ts
class MyPlugin implements Plugin {
  onTraceLoad(ctx: PluginContextTrace): void {
    ctx.registerTrack({
      uri: 'dev.MyPlugin#ExampleTrack',
      displayName: 'My Example Track',
      track: ({trackKey}) => {
        return new MySliceTrack({engine: ctx.engine, trackKey});
      },
    });
  }
}
```

`PluginContextTrace.registerTrack()` takes the following arguments:
 - `uri`: A unique reference to this track.
 - `displayName`: Optional: Not presently used, will be used as the track title in future.
 - `track`: The track factory -> a function which returns a `Track` object.
 - `tags`: Optional: Presently unused, a dict of key-value pairs which will be used to indicate ordering and grouping in the future.
 - `kind`: Optional: Legacy support for interaction with various subsystems, such as the various aggregation and flows controllers.
 - `trackids`: Optional: Legacy support for interacting with the flows subsystem and various linking systems.
 - `cpu`: Optional: Specify the CPU number associated with this track (if any). Used for participation with the aggregation and search subsystems.
 - `utid`: Optional: Specify the UTID associated with this track. Used for participation with the aggregation subsystem.
 - `upid`: Optional: Specify the UPID associated with this track. Used for participation with the aggregation subsystem.

#### Adding Tracks to the Timeline

Once a track is registered, it may be added to the timeline directly, or by adding it as a "default" track. 

If you are unsure of which one to use, add it as a default track.

##### Adding a Default Track
The default track list is the list of tracks that appear when a fresh trace is loaded (i.e. when **not** loading a permalink). Use `PluginContextTrace.addDefaultTrack()` to add your track to the default track list.

```ts
class MyPlugin implements Plugin {
  onTraceLoad(ctx: PluginContextTrace): void {
    ctx.registerTrack({
      // ... as above ...
    });
    ctx.addDefaultTrack({
      uri: 'dev.MyPlugin#ExampleTrack',
      displayName: 'My Example Track',
      sortKey: PrimaryTrackSortKey.COUNTER_TRACK,
    });
  }
}
```

> Note: Calling `addDefaultTrack` doesn't immediately add the track to the timeline, it just adds it to an internal list of "default" tracks. When loading a trace for the first time, this list is used to initialize the track list in the timeline, which happens just after all plugin's `onTraceLoad` hooks are called, so if we call `addDefaultTrack` from within `onTraceLoad`, your track should appear on the timeline.

> When loading from a permalink, this list is ignored, as the track list from when the permalink was saves is used instead. The philosophy is this: The user controls which tracks they see on the timeline. Any modifications to this track list should only be as a result of a direct user action. Plugins should not take control of this list (aside from within a command callback, which is a user action).

`addDefaultTrack` takes the following arguments:
 - `uri`: This should match the URI of the registered track.
 - `displayName`: The track title.
 - `sortKey`: Optional: Sort key used for ordering tracks within a group.
 - `params`: Optional: Set of initial params which are passed back to the track and the track factory when it's created. This allows us to register one track and instantiate it multiple times with different params.

Registering and adding a track as a default track is such a common pattern that there is a shortcut for doing both in one go: `addStaticTrack`, which saves having to repeat the URI and title.

```ts
class MyPlugin implements Plugin {
  onTraceLoad(ctx: PluginContextTrace): void {
    ctx.addStaticTrack({
      uri: 'dev.MyPlugin#ExampleTrack',
      displayName: 'My Example Track',
      track: ({trackKey}) => {
        return new MySliceTrack({engine: ctx.engine, trackKey});
      },
      sortKey: PrimaryTrackSortKey.COUNTER_TRACK,
    });
  }
}
```

##### Adding a Track Directly
Sometimes we want to define commands that directly manipulate the list of tracks on the timeline. We can do this using the `timeline.addTrack` API.

```ts
class MyPlugin implements Plugin {
  onTraceLoad(ctx: PluginContextTrace): void {
    ctx.registerTrack({
      // ... as above ...
    });

    // Register an example command that directly adds a new track to the timeline
    ctx.registerCommand({
      id: 'dev.MyPlugin#AddMyTrack',
      name: 'Add my track',
      callback: () => {
        ctx.timeline.addTrack(
          'dev.MyPlugin#ExampleTrack',
          'My Example Track',
          {
            foo: 'bar',
          },
        );
      },
    });
  }
}
```

`timeline.addTrack` takes the following args:
- `uri`: This should match the URI of the registered track.
- `displayName`: The track title.
- `params`: Optional: Set of initial params which are passed back to the track and the track factory when it's created. This allows us to register one track and instantiate it multiple times with different params.

#### Track Params
TBD

#### Track Decider
There is a large block of code that adds tracks to the timeline which lives in `track_decider.ts`. In many ways this is an alternative to default tracks, but contains a lot of business logic about how to group and order tracks, that is difficult to remove. 

Track decider should be considered deprecated and will be removed soon, but it is still depended on by many tracks and plugins to sort to group tracks in very specific ways.

New tracks and plugins should use default tracks instead. This interface will be improved in the future to allow more control over track grouping and sorting.

### Tabs
TBD

### Metric Visualisations
TBD

Examples:
- [dev.perfetto.AndroidBinderViz](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/plugins/dev.perfetto.AndroidBinderViz/index.ts).

### State
NOTE: It is important to consider version skew when using persistent state.

Plugins can persist information into permalinks. This allows plugins
to gracefully handle permalinking and is an opt-in - not automatic -
mechanism.

Persistent plugin state works using a `Store<T>` where `T` is some JSON
serializable object.
`Store` is implemented [here](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/frontend/store.ts).
`Store` allows for reading and writing `T`.
Reading:
```typescript
interface Foo {
  bar: string;
}

const store: Store<Foo> = getFooStoreSomehow();

// store.state is immutable and must not be edited.
const foo = store.state.foo;
const bar = foo.bar;

console.log(bar);
```

Writing:
```typescript
interface Foo {
  bar: string;
}

const store: Store<Foo> = getFooStoreSomehow();

store.edit((draft) => {
  draft.foo.bar = 'Hello, world!';
});

console.log(store.state.foo.bar);
// > Hello, world!
```

First define an interface for your specific plugin state.
```typescript
interface MyState {
  favouriteSlices: MySliceInfo[];
}
```

To access permalink state, call `mountStore()` on your `PluginContextTrace`
object, passing in a migration function.
```typescript
class MyPlugin implements Plugin {
  async onTraceLoad(ctx: PluginContextTrace): Promise<void> {
    const store = ctx.mountStore(migrate);
  }
}

function migrate(initialState: unknown): MyState {
  // ...
}
```

When it comes to migration, there are two cases to consider:
- Loading a new trace
- Loading from a permalink

In case of a new trace, your migration function is called with `undefined`. In
this case you should return a default version of `MyState`:
```typescript
const DEFAULT = {favouriteSlices: []};

function migrate(initialState: unknown): MyState {
  if (initialState === undefined) {
    // Return default version of MyState.
    return DEFAULT;
  } else {
    // Migrate old version here.
  }
}
```

In the permalink case, your migration function is called with the state of the
plugin store at the time the permalink was generated. This may be from an older
or newer version of the plugin.

**Plugins must not make assumptions about the contents of `initialState`!**

In this case you need to carefully validate the state object. This could be
achieved in several ways, none of which are particularly straight forward. State
migration is difficult!

One brute force way would be to use a version number.

```typescript
interface MyState {
  version: number;
  favouriteSlices: MySliceInfo[];
}

const VERSION = 3;
const DEFAULT = {favouriteSlices: []};

function migrate(initialState: unknown): MyState {
  if (initialState && (initialState as {version: any}).version === VERSION) {
    // Version number checks out, assume the structure is correct.
    return initialState as State;
  } else {
    // Null, undefined, or bad version number - return default value.
    return DEFAULT;
  }
}
```

You'll need to remember to update your version number when making changes!
Migration should be unit-tested to ensure compatibility.

Examples:
- [dev.perfetto.ExampleState](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/plugins/dev.perfetto.ExampleState/index.ts).

## Guide to the plugin API
The plugin interfaces are defined in [ui/src/public/index.ts](https://cs.android.com/android/platform/superproject/main/+/main:external/perfetto/ui/src/public/index.ts).


## Default plugins
TBD

## Misc notes
- Plugins must be licensed under
  [Apache-2.0](https://spdx.org/licenses/Apache-2.0.html)
  the same as all other code in the repository.
- Plugins are the responsibility of the OWNERS of that plugin to
  maintain, not the responsibility of the Perfetto team. All
  efforts will be made to keep the plugin API stable and existing
  plugins working however plugins that remain unmaintained for long
  periods of time will be disabled and ultimately deleted.

