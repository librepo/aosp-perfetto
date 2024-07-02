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

// @ts-ignore - if it already exists as a readonly property, this is a no-op anyway
Symbol.dispose ??= Symbol('Symbol.dispose');

// @ts-ignore - if it already exists as a readonly property, this is a no-op anyway
Symbol.asyncDispose ??= Symbol('Symbol.asyncDispose');

if (typeof global.DisposableStack === 'undefined') {
  class ShimDisposableStack implements Disposable {
    private readonly resources: Disposable[];
    private isDisposed = false;

    constructor() {
      this.resources = [];
    }

    use<T extends Disposable | null | undefined>(res: T): T {
      if (res == null) return res;
      this.resources.push(res);
      return res;
    }

    defer(onDispose: () => void) {
      this.resources.push({
        [Symbol.dispose]: onDispose,
      });
    }

    [Symbol.dispose]() {
      this.isDisposed = true;
      while (true) {
        const res = this.resources.pop();
        if (res === undefined) {
          break;
        }
        res[Symbol.dispose]();
      }
    }

    dispose() {
      this[Symbol.dispose]();
    }

    adopt<T>(value: T, onDispose: (value: T) => void): T {
      this.resources.push({
        [Symbol.dispose]: () => onDispose(value),
      });
      return value;
    }

    move(): DisposableStack {
      const other = new ShimDisposableStack();
      for (const res of this.resources) {
        other.resources.push(res);
      }
      this.resources.length = 0;
      return other;
    }

    readonly [Symbol.toStringTag]: string = 'DisposableStack';

    get disposed(): boolean {
      return this.isDisposed;
    }
  }

  global.DisposableStack = ShimDisposableStack;
}

if (typeof global.AsyncDisposableStack === 'undefined') {
  class ShimAsyncDisposableStack implements AsyncDisposable {
    private readonly resources: AsyncDisposable[];
    private isDisposed = false;

    constructor() {
      this.resources = [];
    }

    use<T extends Disposable | AsyncDisposable | null | undefined>(res: T): T {
      if (res == null) return res;

      console.warn(res);

      if (Symbol.asyncDispose in res) {
        this.resources.push(res);
      } else if (Symbol.dispose in res) {
        this.resources.push({
          [Symbol.asyncDispose]: async () => {
            res[Symbol.dispose]();
          },
        });
      }

      return res;
    }

    defer(onDispose: () => Promise<void>) {
      this.resources.push({
        [Symbol.asyncDispose]: onDispose,
      });
    }

    async [Symbol.asyncDispose]() {
      this.isDisposed = true;
      while (true) {
        const res = this.resources.pop();
        if (res === undefined) {
          break;
        }
        await res[Symbol.asyncDispose]();
      }
    }

    disposeAsync(): Promise<void> {
      return this[Symbol.asyncDispose]();
    }

    adopt<T>(value: T, onDispose: (value: T) => Promise<void>): T {
      this.resources.push({
        [Symbol.asyncDispose]: async () => onDispose(value),
      });
      return value;
    }

    move(): AsyncDisposableStack {
      const other = new ShimAsyncDisposableStack();
      for (const res of this.resources) {
        other.resources.push(res);
      }
      this.resources.length = 0;
      return other;
    }

    readonly [Symbol.toStringTag]: string = 'AsyncDisposableStack';

    get disposed(): boolean {
      return this.isDisposed;
    }
  }

  global.AsyncDisposableStack = ShimAsyncDisposableStack;
}
