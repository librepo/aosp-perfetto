// Copyright (C) 2024 The Android Open Source Project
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

import {getOrCreate} from './utils';

// eslint-disable-next-line @typescript-eslint/no-explicit-any
type ListenerFunction = (...args: any[]) => unknown | Promise<unknown>;

// Defines the type of the interface that the user must pass us, e.g.:
// interface TestEvents {
//   voidEvent: (): void => {},
//   eventWithArgs: (x: number, y: string): void => {},
//   asyncEvent: async (x: number): Promise<void> => {},
// }
export type EventDefs = Record<string, ListenerFunction>;

export interface Listenable<E extends EventDefs> {
  addEventListener<K extends keyof E>(eventName: K, handler: E[K]): Disposable;
}

/**
 * A class to create event sources and listeners.
 * Example usage:
 * interface MyEvents {
 *  pageLoad: (): void => {},
 *  error: (errorCode: number, msg: string): void => {},
 *  pageUnloadAsync: (): Promise<void> => {},
 * }
 *
 * class MyPage extends Events<MyEvents> {
 *  ...
 *  this.emitEvent('pageLoad');
 *  this.emitEvent('error', 404, 'Not Found');
 *
 *  // This will await that all handlers have resolved
 *  await this.emitEvent('pageUnloadAsync');
 * }
 */
export class Events<E extends EventDefs> implements Listenable<E> {
  private readonly eventMap = new Map<keyof E, Array<ListenerFunction>>();

  constructor(private eventTypes: E) {}

  addEventListener<Key extends keyof E>(
    eventName: Key,
    listener: E[Key],
  ): Disposable {
    const listeners = getOrCreate(this.eventMap, eventName, () => []);
    listeners.push(listener);
    return {
      [Symbol.dispose]() {
        // Erase the handler from the array. (splice(length, 1) is a no-op).
        const pos = listeners.indexOf(listener);
        listeners.splice(pos >= 0 ? pos : listeners.length, 1);
      },
    };
  }

  supportsEvent<Key extends keyof E>(
    eventName: Key | string,
  ): eventName is Key {
    return eventName in this.eventTypes;
  }

  async emitEvent<Key extends keyof E>(
    eventName: Key,
    ...args: Parameters<E[Key]>
  ): Promise<void> {
    const listeners = this.eventMap.get(eventName) ?? [];
    const promises: unknown[] = [];
    for (const listener of listeners) {
      const res = listener(...args);
      if (res instanceof Promise) {
        promises.push(res);
      }
    }
    await Promise.all(promises);
  }
}

/**
 * This function adds an event listener to one of the event targets passed in
 * input, which support this event. The event targets passed must support a
 * disjoint set of events.
 * The use case is the following:
 * We have App that supports N events and Trace that supports M events. But
 * because Trace extends App, it must support also the base App events. So when
 * it comes to adding an event listener to Trace we need to figure out whether
 * the event listener should be registered on App or Trace itself.
 * This function figures out which of the many event targets is the one where
 * the event should be registered.
 * @param eventTargets an array of Events classes that support disjoint events.
 * @param eventName The name of the event.
 * @param listener The event listener.
 * @returns A disposable interface to remove the event listener.
 */
export function addEventListenerToMany(
  // eslint-disable-next-line @typescript-eslint/no-explicit-any
  eventTargets: Events<any>[],
  eventName: string,
  listener: ListenerFunction,
): Disposable {
  for (const eventTarget of eventTargets) {
    if (eventTarget.supportsEvent(eventName)) {
      return eventTarget.addEventListener(eventName, listener);
    }
  }
  throw new Error(`Event ${eventName} not supported`);
}
