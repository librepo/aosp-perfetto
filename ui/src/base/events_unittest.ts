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
import {EvtSource} from './events';

describe('Events', () => {
  test('voidEvent', () => {
    const ev = new EvtSource<void>();
    const calls: string[] = [];
    ev.listen(() => calls.push('listener1'));
    ev.listen(() => calls.push('listener2'));
    ev.emit();
    expect(calls).toEqual(['listener1', 'listener2']);
    ev.emit();
    expect(calls).toEqual(['listener1', 'listener2', 'listener1', 'listener2']);
  });

  test('eventWithArgs', () => {
    const ev = new EvtSource<number>();
    const argsReceived = new Array<number>();
    ev.listen((n: number) => argsReceived.push(n));
    ev.emit(1);
    ev.emit(2);
    expect(argsReceived).toEqual([1, 2]);
  });

  test('asyncEvent', async () => {
    const ev = new EvtSource<number>();
    const argsReceived = new Array<number>();
    ev.listen((n: number) => {
      const promise = defer<void>();
      setTimeout(() => {
        argsReceived.push(n);
        promise.resolve();
      }, 0);
      return promise;
    });
    await ev.emit(1);
    await ev.emit(2);
    await ev.emit(3);
    expect(argsReceived).toEqual([1, 2, 3]);
  });
});
