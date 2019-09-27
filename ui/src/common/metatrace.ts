// Copyright (C) 2019 The Android Open Source Project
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

import { PerfettoMetatrace } from './protos';
import { assertExists } from '../base/logging';
import { Writer } from 'protobufjs/minimal';

function nowNs() {
  return (performance.timeOrigin + performance.now()) * 1e6;
}

export class MetatraceEvent {
  private _startTimeNs: number;
  private _name: string;

  constructor(name: string) {
    this._name = name;
    this._startTimeNs = Metatrace.enabled ? nowNs() : 0;
  }

  finish() {
    if (this._startTimeNs === 0) return;  // Wasn't enabled.
    const durNs = nowNs() - this._startTimeNs;
    Metatrace.addEvent(this._name, this._startTimeNs, durNs);
  }
}

export class Metatrace {
  private static _initializing = false;
  private static _db?: IDBDatabase;
  private static _queue: Uint8Array[] = [];
  private static _fakeTid = 0;
  static enabled = false;

  private static maybeInitialize() {
    if (this._db || this._initializing) return;
    this._initializing = true;
    this._fakeTid = location.pathname.length;
    console.log('Initializing metatrace from ' + location.pathname);
    const req = indexedDB.open('metatrace', 1);
    req.addEventListener('error', () => { console.error(req.error); });
    req.addEventListener('upgradeneeded', () => {
      const db = req.result;
      db.createObjectStore('events', { autoIncrement: true });
    });
    req.addEventListener('success', () => {
      this._db = req.result;
      this._initializing = false;
      const transaction = this._db.transaction(['events'], 'readwrite');
      const objStore = transaction.objectStore('events');
      // Clear the db only from the main thread.
      if (self.document !== undefined) objStore.clear();
      for (const packet of this._queue) {
        objStore.add(packet);
      }
    });
  }

  static beginEvent(name: string) {
    return new MetatraceEvent(name);
  }

  static addEvent(name: string, startNs: number, durationNs: number) {
    if (!this.enabled) return;
    const evt = new PerfettoMetatrace();
    evt.eventDurationNs = ~~(durationNs);
    evt.eventName = name;
    evt.threadId = this._fakeTid;
    this.addMetatrace(startNs, evt);
  }

  static addCounter(name: string,value: number) {
    if (!this.enabled) return;
    const evt = new PerfettoMetatrace();
    evt.counterValue = ~~(value);
    evt.eventName = name;
    evt.threadId = this._fakeTid;
    this.addMetatrace(nowNs(), evt);
  }

  private static addMetatrace(startNs: number, evt: PerfettoMetatrace) {
    const writer = new Writer();
    writer.uint32(1 << 3 | 2);   // Trace packet (ID=1), length delimited (0x2).
    writer.fork();  // Start nested TracePacket.

    // Set timestamp.
    writer.uint32(8 << 3);
    writer.uint64(~~startNs);

    writer.uint32(49 << 3 | 2);  // PerfettoMetatrace field.
    PerfettoMetatrace.encode(evt, writer.fork());
    writer.ldelim(); // End PerfettoMetatrace field.

    writer.ldelim();  // End TracePacket.

    const packet = writer.finish();
    if (!this._db) {
      this._queue.push(packet);
      this.maybeInitialize();
      return;
    }

    const transaction = this._db.transaction(['events'], 'readwrite');
    transaction.objectStore('events').add(packet);
  }

  static export() {
    if (!this._db) return;
    const transaction = this._db.transaction(['events'], 'readonly');
    const req = transaction.objectStore('events').getAll();
    req.addEventListener('success', () => {
      const events: Uint8Array[] = assertExists(req.result);
      const totLen = events.map(arr => arr.length).reduce((x, y) => x + y);
      const trace = new ArrayBuffer(totLen);
      let offset = 0;
      for (const event of events) {
        new Uint8Array(trace, offset, event.length).set(event);
        offset += event.length;
      }
      // console.log(btoa(String.fromCharCode(...new Uint8Array(trace)))); // DNS
      const newWindow = window.open(location.origin, 'MetatraceWindow')!;

      const pingTimer = setInterval(() => {
        newWindow.postMessage('PING', location.origin);
      }, 500);

      const msgHandler = (evt : MessageEvent) => {
        if (evt.data === 'PONG') {
          clearInterval(pingTimer);
          newWindow.postMessage(trace, location.origin, [trace]);
          window.removeEventListener('message', msgHandler);
        }
      };

      window.addEventListener('message', msgHandler, {passive: true});
    });
  }
}

// For devtools-based debugging.
(self as {} as { Metatrace: {} }).Metatrace = Metatrace;
