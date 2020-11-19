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

import {defer} from './deferred';
import {assertExists, assertFalse, assertTrue} from './logging';

// TODO make it StreamData | StreamError.
export interface StreamEvent<T> {
  hasMore: boolean;
  data?: T;
  error?: Error;
}

export type StreamReader<T> = (event: StreamEvent<T>) => void;

// TODO rename to something like AtomicStream / DatagramStream to explain this
// won't merge things.
export interface Stream<T> {
  // Attaches an event listener to the stream that gets notified of all events.
  // A stream can have at most one reader attached.
  attachStreamReader(reader: StreamReader<T>): void;
  detachStreamReader(): void;
  eof(): boolean;

  // Writer side:
  append(data: T, hasMore: boolean): void;
  reject(error: Error): void;
  // TODO maybe have a dedicated close() method. JS streams do the |done|
  // flagging separately.

  // Resolves the returned promise when one event is available in the queue.
  // This is the equivalent of attaching a callback and detaching it immediately
  // after one event is received.
  waitOne(): Promise<T>;
}

class StreamImpl<T> implements Stream<T> {
  private queue = new Array<StreamEvent<T>>();
  private reader?: StreamReader<T>;
  private pumpingEventsIntoReader = false;
  private eofReached = false;

  attachStreamReader(reader: StreamReader<T>): void {
    assertTrue(this.reader === undefined);
    this.reader = reader;

    // If there are events queued in the meantime, pass them to the newly added
    // reader. Do this in a separate task to avoid unexpected re-entracies.
    if (this.queue.length > 0) {
      setTimeout(() => this.pumpQueuedEventsIntoReader(), 0);
    }
  }

  detachStreamReader(): void {
    assertExists(this.reader);
    this.reader = undefined;
  }

  append(data: T, hasMore = false) {
    this.queue.push({data, hasMore});
    this.pumpQueuedEventsIntoReader();
  }

  reject(error: Error) {
    this.queue.push({error, hasMore: false});
    this.pumpQueuedEventsIntoReader();
  }

  eof() {
    return this.eofReached;
  }

  waitOne(): Promise<T> {
    const promise = defer<T>();
    if (this.eofReached) {
      promise.reject(new Error('Stream reached EOF'));
      return promise;
    }
    this.attachStreamReader((evt: StreamEvent<T>) => {
      this.detachStreamReader();
      if (evt.error !== undefined) {
        promise.reject(evt.error);
      } else {
        promise.resolve(assertExists(evt.data));
      }
    });
    return promise;
  }

  private pumpQueuedEventsIntoReader() {
    if (this.pumpingEventsIntoReader) return;
    this.pumpingEventsIntoReader = true;
    const initialLen = this.queue.length;  // To avoid livelocks.
    try {
      for (let i = 0;
           i < initialLen && this.queue.length > 0 && this.reader !== undefined;
           i++) {
        const evt = assertExists(this.queue.shift());
        if (!evt.hasMore) {
          assertFalse(this.eofReached);
          this.eofReached = true;
        }
        this.reader(evt);
      }
      // If there are still events in the queue, post them in a different task.
      if (this.queue.length > 0) {
        setTimeout(() => this.pumpQueuedEventsIntoReader(), 0);
      }
    } finally {
      this.pumpingEventsIntoReader = false;
    }
  }
}

export function createStream<T>() {
  return new StreamImpl<T>();
}
