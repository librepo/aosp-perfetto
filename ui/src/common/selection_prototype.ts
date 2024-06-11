/*
A proposal on how to handle selection in the UI (single and multi, but NOT area,
which should use EventSet)

What I want to achieve:
- I want a way to have selection objects in the UI as storngly typed objects,
  so people can use autocompletion and discover things. Thinking more, I don't
  like hjd@'s initial proposal of "everyting is an event set", because turns
  very simple case into duct-type-checking and I can foresee code everywhere
  going "does this look like a slice?". Also I can foresee problems where people
  detect the wrong type, because some things (e.g. metric slices) look like
  slices but then are not backed by the same tables.

- Selection is NOT a mutually exclusive type. For instance a
  Slice{span, start, dur} is also a Span{start,dur}. If the emitter of a
  selection (a Track) says "this is a Slice", some code elsewhere that wants
  to reacts to Spans should be able to do so (e.g. when you select a Slice or
  a Counter or a HeapDump in a track, the AndroidLogsPanel should be able to
  highlight the rows that bound that timestamp, without having to know the N
  specific types of the selection).

- This is not as simple as "selections objects inherhit from each other". In
  fact a selection object can have different types that are unrelated with each
  other. For instance a selection can be a Slice (and hence a Span) but also
  a SqlTableReference{table_name, column_name, column_value}. However An
  AndroidLogEvent is also a SqlTableReference but is not a Slice or a Span.

- I want the selection emitter (e.g. the Track's onClick handler) to:
  - Set the selection type caring only about the most derived type. A Slice
   Track should just say "My selection is a Slice". Something else should figure
   out that a Slice is also a Span, the track should not bother adding a
   selection for each base type, as that doesn't scale (if you want to add a new
   intermediate base type then you need to update all tracks).
  - Be able to set multiple types of selection at once, so they can say
    "The current selection is both a slice and a SqlTableReference"

- I want the selection receiver / handler to:
  - Be able to retrieve the selection if it knows only a base type.
  - Be able to register handler for that type.

- Furthermore I want plugins to be able to define custom selection types, and
  use them within a plugin (and one day across plugins if we allow x-deps).
  So I don't want the core to know all the possible the selection types.

The solution I found is based on using classes ratehr than interfaces, and using
the Class object (not the instance) as "markers" (e.g. as map keys)
*/

import {Time, duration, time} from '../base/time';

// -----------------------------------------------------------------------------
// Possible types of selections
// -----------------------------------------------------------------------------

// The base class for all selection types. All selection types inherit from this
// TODO: actually this is more for documentation purposes and doesn't seem to
// be strictly needed, we could remove it if it's too bothersome.
abstract class SelBase {}


// Defines the current selection as a trackUri + eventId.
class SelTrackSource {
  constructor(
    public readonly trackUri: string,
    public readonly eventId: string,
  ) {}
}

// Identifies the time bounds of the current selection.
class SelSpan extends SelBase {
  constructor(public readonly start: time, public readonly dur: duration) {
    super();
  }
}

// For slices.
class SelSlice extends SelSpan {
  constructor(
    public readonly name: string,
    public readonly start: time,
    public readonly dur: duration,
  ) {
    super(start, dur);
  }
}

class SelSqlReference extends SelBase {
  constructor(
    public readonly tableName: string,
    public readonly columnName: string,
    public readonly value: string,
  ) {
    super();
  }
}

// TODO SelCounter, SelHeapDump etc etc


// -----------------------------------------------------------------------------
// Internal implementation
// -----------------------------------------------------------------------------


// The class type for T, i.e. what you obtain typing console.log(T) having
// previously defined `class T {}`
interface Constructor<T> { new (...args: any): T; }
type SelectionClass<T = SelBase> = Constructor<T>;

// The SelectionContext holds the information about the current selection.
// It's a map from the Class  type (e.g. SelSlice, SelSpan) to the actual
// selection instance. The peculiarity is that at insertion-time we walk all
// the base classes and add the same instance for each class type. This is to
// allow later lookups for base types.
// e.g. doing ctx.add(slice) results in the map being
// SelSlice -> slice
// SelSpan -> slice

interface SelectionContext {
  get<T extends SelBase>(clazz: SelectionClass<T>): T | undefined;
}

class SelectionContextImpl implements SelectionContext {
  // This is
  private _map = new Map<SelectionClass, SelBase>();

  add(selectionObj: SelBase) {
    // Walk all the base classes and add an entry for each base type.
    for (
      let clazz = selectionObj.constructor as Constructor<SelBase>;
      clazz && clazz !== SelBase;
      clazz = Object.getPrototypeOf(clazz)
    ) {
      this._map.set(clazz, selectionObj);
    }
  }

  get<T extends SelBase>(clazz: SelectionClass<T>): T | undefined {
    return this._map.get(clazz) as T | undefined;
  }

  entries() { return this._map.entries(); }
}

// A function that takes a selection object as argument.
// Generally I expect most handlers to care only about the first argument and
// ignore the second one.
// The second argument can be used to solve the following problem: imagine you
// add a handler for a SqlTableReference, but then in the code at some point
// you want to ask "is this also a slice?". You need a way to query the other
// types, so you can go ctx.get(SelSlice) !== undefined.
type SelectionHandler<T extends SelBase> = (selection: T, ctx: SelectionContext) => void;



// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

class PluginApi {
  private _selCtx = new SelectionContextImpl();
  private _handlers = new Map<SelectionClass, Set<SelectionHandler<any>>>();

  getSelection<T extends SelBase>(clazz: SelectionClass<T>): T | undefined {
    return this._selCtx.get(clazz);
  }

  setSelection(...args: SelBase[]): void {
    console.group('Setting selection to ', ...args);
    this._selCtx = new SelectionContextImpl();
    for (const arg of args) {
      this._selCtx.add(arg);
    }

    // Invoke the handlers
    for (const [clazz, selection] of this._selCtx.entries()) {
      const handlers = this._handlers.get(clazz);
      if (handlers === undefined) continue;
      for (const handler of handlers) {
        handler(selection, this._selCtx);
      }
    }
    console.groupEnd();
  }

  addSelectionChangeHandler<T extends SelBase>(clazz: SelectionClass<T>, handler: SelectionHandler<T>) {
    let handlers = this._handlers.get(clazz);
    if (handlers === undefined) {
      handlers = new Set<SelectionHandler<any>>();
      this._handlers.set(clazz, handlers);
    }
    handlers.add(handler);
  }
}

// -----------------------------------------------------------------------------
// Example usage
// -----------------------------------------------------------------------------

export function selectionExample() {
  const api = new PluginApi();
  api.setSelection(new SelSpan(Time.fromSeconds(1), Time.fromSeconds(2)));
  console.log(api.getSelection(SelSlice)); // undefined  (A slice is a span but not viceversa)
  console.log(api.getSelection(SelSpan)); // Returns the object
  console.log(api.getSelection(SelTrackSource)); // undefined

  api.setSelection(
    new SelSlice('name', Time.fromSeconds(1), Time.fromSeconds(2)),
    new SelTrackSource('dev.perfetto.mytrack', '1234')
  );
  console.log(api.getSelection(SelSlice)); // Returns the 1st object
  console.log(api.getSelection(SelSpan)); // Returns the 1st object
  console.log(api.getSelection(SelTrackSource)); // Returns the 2ns object
  console.log(api.getSelection(SelSqlReference)); // undefined


  // Testing handlers

  api.addSelectionChangeHandler(SelSpan,  (sel: SelSpan) => {
    console.log('Selection is a Span:', sel);
  });
  api.addSelectionChangeHandler(SelSlice, (sel: SelSlice) => {
    console.log('Selection is a Slice:', sel);
  });
  api.setSelection(new SelSpan(Time.fromSeconds(1), Time.fromSeconds(2)));
  api.setSelection(
    new SelSlice('name', Time.fromSeconds(1), Time.fromSeconds(2)),
  );

}
