// Copyright (C) 2023 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import m from 'mithril';

import {LegacySelection} from '../common/state';
import {BottomTab} from '../frontend/bottom_tab';

import {LegacyDetailsPanel, Tab} from '.';
import {duration, time} from '../base/time';
import {Optional} from '../base/utils';
import {assertFalse, assertTrue} from '../base/logging';

export function getTrackName(
  args: Partial<{
    name: string | null;
    utid: number | null;
    processName: string | null;
    pid: number | null;
    threadName: string | null;
    tid: number | null;
    upid: number | null;
    userName: string | null;
    uid: number | null;
    kind: string;
    threadTrack: boolean;
    uidTrack: boolean;
  }>,
) {
  const {
    name,
    upid,
    utid,
    processName,
    threadName,
    pid,
    tid,
    userName,
    uid,
    kind,
    threadTrack,
    uidTrack,
  } = args;

  const hasName = name !== undefined && name !== null && name !== '[NULL]';
  const hasUpid = upid !== undefined && upid !== null;
  const hasUtid = utid !== undefined && utid !== null;
  const hasProcessName = processName !== undefined && processName !== null;
  const hasThreadName = threadName !== undefined && threadName !== null;
  const hasUserName = userName !== undefined && userName !== null;
  const hasTid = tid !== undefined && tid !== null;
  const hasPid = pid !== undefined && pid !== null;
  const hasUid = uid !== undefined && uid !== null;
  const hasKind = kind !== undefined;
  const isThreadTrack = threadTrack !== undefined && threadTrack;
  const isUidTrack = uidTrack !== undefined && uidTrack;

  // If we don't have any useful information (better than
  // upid/utid) we show the track kind to help with tracking
  // down where this is coming from.
  const kindSuffix = hasKind ? ` (${kind})` : '';

  if (isThreadTrack && hasName && hasTid) {
    return `${name} (${tid})`;
  } else if (isUidTrack && hasName && hasUserName) {
    return `${name} (${userName})`;
  } else if (isUidTrack && hasName && hasUid) {
    return `${name} ${uid}`;
  } else if (hasName) {
    return `${name}`;
  } else if (hasUpid && hasPid && hasProcessName) {
    return `${processName} ${pid}`;
  } else if (hasUpid && hasPid) {
    return `Process ${pid}`;
  } else if (hasThreadName && hasTid) {
    return `${threadName} ${tid}`;
  } else if (hasTid) {
    return `Thread ${tid}`;
  } else if (hasUpid) {
    return `upid: ${upid}${kindSuffix}`;
  } else if (hasUtid) {
    return `utid: ${utid}${kindSuffix}`;
  } else if (hasUid) {
    return `uid: ${uid}${kindSuffix}`;
  } else if (hasKind) {
    return `Unnamed ${kind}`;
  }
  return 'Unknown';
}

export interface BottomTabAdapterAttrs {
  tabFactory: (sel: LegacySelection) => BottomTab | undefined;
}

/**
 * This adapter wraps a BottomTab, converting it into a the new "current
 * selection" API.
 * This adapter is required because most bottom tab implementations expect to
 * be created when the selection changes, however current selection sections
 * stick around in memory forever and produce a section only when they detect a
 * relevant selection.
 * This adapter, given a bottom tab factory function, will simply call the
 * factory function whenever the selection changes. It's up to the implementer
 * to work out whether the selection is relevant and to construct a bottom tab.
 *
 * @example
 * new BottomTabAdapter({
      tabFactory: (sel) => {
        if (sel.kind !== 'SLICE') {
          return undefined;
        }
        return new ChromeSliceDetailsTab({
          config: {
            table: sel.table ?? 'slice',
            id: sel.id,
          },
          engine: ctx.engine,
          uuid: uuidv4(),
        });
      },
    })
 */
export class BottomTabToSCSAdapter implements LegacyDetailsPanel {
  private oldSelection?: LegacySelection;
  private bottomTab?: BottomTab;
  private attrs: BottomTabAdapterAttrs;

  constructor(attrs: BottomTabAdapterAttrs) {
    this.attrs = attrs;
  }

  render(selection: LegacySelection): m.Children {
    // Detect selection changes, assuming selection is immutable
    if (selection !== this.oldSelection) {
      this.oldSelection = selection;
      this.bottomTab = this.attrs.tabFactory(selection);
    }

    return this.bottomTab?.renderPanel();
  }

  // Note: Must be called after render()
  isLoading(): boolean {
    return this.bottomTab?.isLoading() ?? false;
  }
}

/**
 * This adapter wraps a BottomTab, converting it to work with the Tab API.
 */
export class BottomTabToTabAdapter implements Tab {
  constructor(private bottomTab: BottomTab) {}

  getTitle(): string {
    return this.bottomTab.getTitle();
  }

  render(): m.Children {
    return this.bottomTab.viewTab();
  }
}

export class URI {
  constructor(private readonly uri: string) {}

  static forSqlRef(table: string, col: string, value: string | number): URI {
    return new URI(`/sql/${table}/${col}/${value}`);
  }

  static parseSqlRef(uri: string) {
    if (!uri.startsWith('/sql/')) return undefined;
    const parts = uri.split('/');
    assertTrue(parts.length === 5 && parts[1] === 'sql');
    return {
      table: parts[2],
      col: parts[3],
      value: parts[4],
    };
  }

  static forTrackEvent(trackKey: string, eventId: string | number): URI {
    return new URI(`/event/${trackKey}/${eventId}`);
  }

  static parseTrackEvent(uri: string) {
    if (!uri.startsWith('/event/')) return undefined;
    const parts = uri.split('/');
    assertTrue(parts.length === 4 && parts[1] === 'event');
    const eventId = parseInt(parts[3]);
    assertFalse(isNaN(eventId));
    return {
      trackKey: parts[2],
      eventId,
    };
  }

  // TODO the state of track uri/uuid/key this is a bit confusing we should
  // rationalize this.
  static forTrack(trackKey: string) {
    return new URI(`/track/${trackKey}`);
  }

  static parseTrack(uri: string) {
    if (!uri.startsWith('/track/')) return undefined;
    const parts = uri.split('/');
    assertTrue(parts.length === 3 && parts[1] === 'track');
    return {
      trackKey: parts[2],
    };
  }

  toString() {
    return this.uri;
  }
}

// Utility class that is used to register generic handlers for URIs. This class
// offers the ability to register matchers like:
// /events/my.track.1  -> Handler1
// /events/my.track.2  -> Handler2
// /events/            -> GenericEventHandler
// /track/             -> GenericTrackHandler
//
// And then allows to match full URIs, starting from the most specific handler
// to the most generic one, e.g.:
// match('/events/my.track.1/1234') -> Handler1
// match('/events/my.track.2/1234') -> Handler2
// match('/events/whatever')        -> GenericEventHandler
// match('/unknown/1234')           -> Undefined
export class UriHandlerMap<T> {
  private _map = new Map<string, T>();

  add(uriPrefix: string, handler: T): void {
    assertTrue(uriPrefix.startsWith('/') && !uriPrefix.endsWith('/'));
    this._map.set(uriPrefix, handler);
  }

  // Takes a full URI like /event/sched_track/1234 and matches it against the
  // registered handlers, trying to match from the most specific one, to the
  // most generic one.
  match(uri: string): Optional<T> {
    assertTrue(uri.startsWith('/') && !uri.endsWith('/'));
    let parts = uri.split('/'); // '/a/b/c' -> ['', 'a', 'b', 'c',]
    while (parts.length > 0) {
      const prefix = parts.join('/');
      const handler = this._map.get(prefix);
      if (handler !== undefined) {
        return handler;
      }
      // Remove the rightmost entry and retry with a more generic handler.
      parts = parts.slice(0, -1);
    }
    return undefined;
  }
}

// The base class for all Info types.
abstract class InfoBase {
  constructor(public readonly uri: URI) {}
}

// Used when we fail to find any info about the event. This is essentially an
// object that will never match any info.get(InfoType) and is used only to
// avoid having to propagate `| undefined` everywhere if the selection info is
// not found.
export class NoInfo extends InfoBase {
  constructor(uri: URI) {
    super(uri);
  }
}

export class EventInfo extends InfoBase {
  constructor(uri: URI, public readonly ts: time) {
    super(uri);
  }
}

export class SpanInfo extends EventInfo {
  constructor(uri: URI, ts: time, public readonly dur: duration) {
    super(uri, ts);
  }
}

export class SqlInfo extends InfoBase {
  constructor(
    uri: URI,
    public readonly table: string,
    public readonly col: string,
    public readonly value: string,
  ) {
    super(uri);
  }
}

export class TrackEventInfo extends InfoBase {
  constructor(
    uri: URI,
    public readonly trackKey: string,
    public readonly eventId: number,
  ) {
    super(uri);
  }
}

// The class type for T, i.e. what you obtain typing console.log(T) having
// previously defined `class T {}`
interface Constructor<T> {
  new (...args: any): T;
}
type InfoClass<T = InfoBase> = Constructor<T>;

export interface Info {
  get<T extends InfoBase>(clazz: InfoClass<T>): T | undefined;
  entries(): IterableIterator<[InfoClass, InfoBase]>;
}

class InfoImpl {
  private _map = new Map<InfoClass, InfoBase>();

  constructor(...args: InfoBase[]) {
    for (const arg of args) {
      // Walk all the base classes and add an entry for each base type.
      for (
        let clazz = arg.constructor as Constructor<InfoBase>;
        clazz && clazz !== InfoBase;
        clazz = Object.getPrototypeOf(clazz)
      ) {
        this._map.set(clazz, arg);
      }
    }
  }

  get<T extends InfoBase>(clazz: InfoClass<T>): T | undefined {
    return this._map.get(clazz) as T | undefined;
  }

  entries() {
    return this._map.entries();
  }
}

export function createInfo(...args: InfoBase[]): Info {
  return new InfoImpl(...args);
}
