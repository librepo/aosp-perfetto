// Copyright (C) 2020 The Android Open Source Project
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

import {Writer} from 'protobufjs/minimal';
import {assertTrue} from '../base/logging';
import {PerfettoMetatrace} from './protos';

// All times are milliseconds, unless otherwise specified.

function nowMs() {
  return performance.timeOrigin + performance.now();
}

export class MetatraceEventObject {
  private _startTime: number;
  private _name: string;

  constructor(name: string) {
    this._name = name;
    this._startTime = Metatrace.enabled ? nowMs() : 0;
  }

  finish() {
    if (this._startTime === 0) return;  // Wasn't enabled.
    Metatrace.addEvent(this._name, this._startTime, nowMs() - this._startTime);
  }
}

interface CompleteMetaEvent {
  ph: 'X';
  name: string;
  ts: number;
  dur: number;
}


interface CounterMetaEvent {
  ph: 'C';
  name: string;
  ts: number;
  value: number;
}

type MetaEvent = CompleteMetaEvent|CounterMetaEvent;

const RING_BUF_SIZE = 16 * 1024;

export class Metatrace {
  private static _ringBuffer = new Array<MetaEvent>(RING_BUF_SIZE);
  private static _wptr = 0;
  static enabled = false;

  static beginEvent(name: string) {
    return new MetatraceEventObject(name);
  }

  static addEvent(name: string, ts: number, dur: number) {
    if (!this.enabled) return;
    this._ringBuffer[this._wptr++] = {
      ph: 'X',
      name,
      ts,
      dur,
    };
  }

  static addCounter(name: string, value: number) {
    if (!this.enabled) return;
    this._ringBuffer[this._wptr++] = {ph: 'C', name, ts: nowMs(), value};
  }


  static export() {
    const writer = new Writer();

    for (let i = this._wptr; i < this._wptr + RING_BUF_SIZE; i++) {
      const evt = this._ringBuffer[i % RING_BUF_SIZE];
      if (evt === undefined) continue;
      this.serializeOneEvent(evt, writer);
    }
    const trace = writer.finish();
    console.log(btoa(String.fromCharCode(...new Uint8Array(trace))));  // DNS

    const newWindow = window.open(location.origin, '_blank')!;
    const pingTimer = setInterval(() => {
      newWindow.postMessage('PING', location.origin);
    }, 100);

    const msgHandler = (evt: MessageEvent) => {
      if (evt.data === 'PONG') {
        clearInterval(pingTimer);
        // Deliberately not transferring the ArrayBuffer. If we do so a 2nd
        // call to export() would fail, because the transfer would detach the
        // ArrayBuffer from the protobufJs slab allocator.
        newWindow.postMessage(trace.buffer, location.origin);
        window.removeEventListener('message', msgHandler);
      }
    };

    window.addEventListener('message', msgHandler, {passive: true});
  }

  private static serializeOneEvent(evt: MetaEvent, writer: Writer) {
    // We need to fill the outer TracePacket by hand because pulling the whole
    // trace_packet.proto in the PBJS translator generates too much JS code.

    writer.uint32(1 << 3 | 2);  // Trace packet (ID=1), length delimited (0x2).
    writer.fork();              // Start nested TracePacket.

    // Set timestamp.
    writer.uint32(8 << 3);
    writer.uint64(evt.ts * 1e6);

    writer.uint32(49 << 3 | 2);  // Begin PerfettoMetatrace field.

    if (evt.ph === 'X') {
      PerfettoMetatrace.encode(
          {
            threadId: 1,
            eventName: evt.name,
            eventDurationNs: evt.dur !== 0 ? (evt.dur * 1e6 - 1) : 0,
          },
          writer.fork());
    } else if (evt.ph === 'C') {
      PerfettoMetatrace.encode(
          {
            threadId: 1,
            counterName: evt.name,
            counterValue: evt.value,
          },
          writer.fork());
    } else {
      assertTrue(false);
    }

    writer.ldelim();  // End PerfettoMetatrace field.
    writer.ldelim();  // End TracePacket.
  }
}

// For devtools-based debugging.
(self as {} as {Metatrace: {}}).Metatrace = Metatrace;
