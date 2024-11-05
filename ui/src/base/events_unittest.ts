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

import {defer} from './deferred';
import {addEventListenerToMany, Events} from './events';

describe('Events', () => {
  const TestEvents = {
    voidEvent: (): void => {},
    eventWithArgs: (_x: number, _y: string): void => {},
    asyncEvent: async (_x: number): Promise<void> => {},
  };

  const OtherEvents = {
    otherEvent1: (): void => {},
    otherEvent2: (_x: string): void => {},
  };

  test('voidEvent', () => {
    const ev = new Events(TestEvents);
    expect(ev.supportsEvent('voidEvent')).toBe(true);
    expect(ev.supportsEvent('eventWithArgs')).toBe(true);
    expect(ev.supportsEvent('unknown')).toBe(false);

    const calls: string[] = [];
    ev.addEventListener('voidEvent', () => calls.push('listener1'));
    ev.addEventListener('voidEvent', () => calls.push('listener2'));
    ev.emitEvent('voidEvent');
    expect(calls).toEqual(['listener1', 'listener2']);
    ev.emitEvent('voidEvent');
    expect(calls).toEqual(['listener1', 'listener2', 'listener1', 'listener2']);
  });

  test('eventWithArgs', () => {
    const ev = new Events(TestEvents);
    const argsReceived = new Array<{x: number; y: string}>();
    ev.addEventListener('eventWithArgs', (x: number, y: string) =>
      argsReceived.push({x, y}),
    );
    ev.emitEvent('eventWithArgs', 1, 'one');
    ev.emitEvent('eventWithArgs', 2, 'two');
    expect(argsReceived).toEqual([
      {x: 1, y: 'one'},
      {x: 2, y: 'two'},
    ]);
  });

  test('asyncEvent', async () => {
    const ev = new Events(TestEvents);
    const argsReceived = new Array<number>();
    ev.addEventListener('asyncEvent', (x: number) => {
      const promise = defer<void>();
      setTimeout(() => {
        argsReceived.push(x);
        promise.resolve();
      }, 0);
      return promise;
    });
    await ev.emitEvent('asyncEvent', 1);
    await ev.emitEvent('asyncEvent', 2);
    await ev.emitEvent('asyncEvent', 3);
    expect(argsReceived).toEqual([1, 2, 3]);
  });

  test('addManyEventListener', async () => {
    const ev1 = new Events(TestEvents);
    const ev2 = new Events(OtherEvents);

    let calls1 = 0;
    let calls2 = 0;

    addEventListenerToMany([ev1, ev2], 'eventWithArgs', (_x: number) => {
      ++calls1;
    });

    addEventListenerToMany([ev1, ev2], 'otherEvent2', (_x: string) => {
      ++calls2;
    });

    await ev1.emitEvent('voidEvent');
    expect(calls1).toEqual(0);
    expect(calls2).toEqual(0);

    await ev1.emitEvent('eventWithArgs', 0, '');
    expect(calls1).toEqual(1);
    expect(calls2).toEqual(0);

    await ev2.emitEvent('otherEvent2', '');
    expect(calls1).toEqual(1);
    expect(calls2).toEqual(1);
  });
});
