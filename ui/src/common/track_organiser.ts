// Copyright (C) 2022 The Android Open Source Project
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

export type Tree<T> = T|Array<Tree<T>>;
export type Primative = number|string|undefined;
export type Command<T> = (ctx: OrganiserCtx<T>) => void;
export type Predicate<T> = (t: T) => boolean;
export type ToPrimitive<T> = (t: T) => Primative;

type SortingTuple<T> = [Primative, number, T];

function comparePrimative(a: Primative, b: Primative): number {
  const isUndefinedA = a === undefined;
  const isUndefinedB = b === undefined;
  if (isUndefinedA || isUndefinedB) {
    if (isUndefinedA && isUndefinedB) {
      return 0;
    } else if (isUndefinedA) {
      return 1;
    } else {
      return -1;
    }
  }
  if (a < b) {
    return -1;
  }
  if (a > b) {
    return 1;
  }
  return 0;
}

function compareSortingTuple<T>(
    a: SortingTuple<T>, b: SortingTuple<T>): number {
  const keyComparison = comparePrimative(a[0], b[0]);
  if (keyComparison !== 0) {
    return keyComparison;
  }
  const indexComparison = comparePrimative(a[1], b[1]);
  if (indexComparison !== 0) {
    return indexComparison;
  }
  return 0;
}

function isLeaf<T>(tree: Tree<T>): tree is T {
  return !Array.isArray(tree);
}

interface GroupingCtx<T> {
  key: ToPrimitive<T>;
  commands: Tree<Command<T>>[];
  parentOutput: Tree<T>[];
}

class OrganiserCtx<T> {
  elements: T[];
  output: Tree<T>[];
  stack: T[][];
  seen: Set<T>;
  groupingCtx?: GroupingCtx<T>;

  constructor(elements: T[]) {
    this.elements = elements;
    this.output = [];
    this.stack = [this.elements.slice()];
    this.seen = new Set();
  }

  peek(): T[] {
    return this.stack[this.stack.length - 1];
  }

  push(): void {
    this.stack.push(this.peek().slice());
  }

  pop(): void {
    this.stack.pop();
    this.stack.push(this.stack.pop()!.filter((t) => !this.seen.has(t)));
  }

  run(commands: Tree<Command<T>>): void {
    if (this.groupingCtx) {
      this.groupingCtx.commands.push(commands);
      return;
    }
    if (isLeaf(commands)) {
      commands(this);
    } else {
      this.push();
      for (const command of commands) {
        this.run(command);
      }
      if (this.groupingCtx) {
        const groupingCtx = this.groupingCtx;
        this.groupingCtx = undefined;
        this.endGroup(groupingCtx);
      }
      this.pop();
    }
  }

  filter(predicate: Predicate<T>): void {
    this.stack.push(this.stack.pop()!.filter(predicate));
  }

  sort(key: ToPrimitive<T>): void {
    const top = this.stack.pop()!;
    const decorated: SortingTuple<T>[] = top.map((t, i) => [key(t), i, t]);
    decorated.sort(compareSortingTuple);
    const undecorated = decorated.map((x) => x[2]);
    this.stack.push(undecorated);
  }

  group(key: ToPrimitive<T>): void {
    this.groupingCtx = {
      key,
      commands: [],
      parentOutput: this.output,
    };
  }

  endGroup(ctx: GroupingCtx<T>) {
    const parentOutput = ctx.parentOutput;
    const top = this.stack.pop()!;
    const groups = new Map<Primative, T[]>();
    for (const t of top) {
      const key = ctx.key(t);
      let group = groups.get(key);
      if (!group) {
        group = [];
        groups.set(key, group);
      }
      group.push(t);
    }
    // Map iteration is guaranteed to be insertion order.
    for (const group of groups.values()) {
      this.output = [];
      this.stack.push(group);
      this.run(ctx.commands);
      this.stack.pop();
      parentOutput.push(this.output);
    }
    this.stack.push(top);
    this.output = ctx.parentOutput;
  }

  take(): void {
    const top = this.stack.pop()!;
    for (const t of top) {
      this.output.push(t);
      this.seen.add(t);
    }
    this.stack.push([]);
  }
}

export function filter<T>(predicate: Predicate<T>): Command<T> {
  return (ctx: OrganiserCtx<T>) => ctx.filter(predicate);
}

export function sort<T>(key: ToPrimitive<T>): Command<T> {
  return (ctx: OrganiserCtx<T>) => ctx.sort(key);
}

export function group<T>(key: ToPrimitive<T>): Command<T> {
  return (ctx: OrganiserCtx<T>) => ctx.group(key);
}

export function take<T>(): Command<T> {
  return (ctx: OrganiserCtx<T>) => ctx.take();
}

export function organise<T>(
    elements: T[], commands: Tree<Command<T>>): Tree<T> {
  const ctx = new OrganiserCtx(elements);
  ctx.run(commands);
  return ctx.output;
}
