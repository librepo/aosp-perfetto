// Copyright (C) 2018 The Android Open Source Project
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

import * as m from 'mithril';

import {perfetto} from '../gen/protos';
import {PerfettoMouseEvent} from './events';
import {globals} from './globals';

import RawFlamegraphData = perfetto.protos.FlamegraphData;
import Unit = RawFlamegraphData.Metric.Unit;

// Height of one 'row' on the flame chart including 1px of whitespace
// below the box.
const NODE_HEIGHT = 20;

function computeColorHue(name: string): number {
  let result = 0;
  for (let i = 0; i < name.length; i += 1) {
    result += name.charCodeAt(i) % 64;
  }
  return result;
}

type HighlightStatus = 'REGULAR'|'DIMMED';

function computeColor(hue: number, highlight: HighlightStatus) {
  return `hsl(${hue}deg, 45%, ${highlight === 'DIMMED' ? 90 : 76}%)`;
}

interface FlamegraphNodeDelegate {
  onFocusChanged(root: FlamegraphNodeBase): void;

  unit: RawFlamegraphData.Metric.Unit;
}

function displayValueAsBytes(value: number): string {
  if (value < 1024) return `${value} B`;
  return displayValueAsKibibytes(value / 1024.0);
}

function displayValueAsKibibytes(value: number): string {
  if (value < 1024) return `${value.toPrecision(4)} KiB`;
  return displayValueAsMebibytes(value / 1024.0);
}

function displayValueAsMebibytes(value: number): string {
  if (value < 1024) return `${value.toPrecision(4)} MiB`;
  return displayValueAsGibibytes(value / 1024.0);
}

function displayValueAsGibibytes(value: number): string {
  return `${value.toPrecision(4)} GiB`;
}

function displayValueAsNanoseconds(value: number): string {
  if (value < 1000) {
    return `${value} ns`;
  }
  return displayValueAsMicroseconds(value / 1000.);
}

function displayValueAsMicroseconds(value: number): string {
  if (value < 1000) {
    return `${value.toPrecision(4)} us`;
  }
  return displayValueAsMilliseconds(value / 1000.);
}

function displayValueAsMilliseconds(value: number): string {
  if (value < 1000) {
    return `${value.toPrecision(4)} ms`;
  }
  return displayValueAsSeconds(value / 1000.);
}

function displayValueAsSeconds(value: number): string {
  if (value < 60) {
    return `${value.toPrecision(4)} s`;
  }
  return displayValueAsMinutes(value / 60.);
}

function displayValueAsMinutes(value: number): string {
  if (value < 60) {
    return `${value.toPrecision(3)} mins`;
  }
  return displayValueAsHours(value / 60.);
}

function displayValueAsHours(value: number): string {
  return `${value.toPrecision(3)} hours`;
}

function displayValueAsCount(value: number) {
  return value.toLocaleString();
}

function displayValue(value: number, unit: Unit): string {
  switch (unit) {
    case Unit.BYTES:
      return displayValueAsBytes(value);
    case Unit.KIBIBYTES:
      return displayValueAsKibibytes(value);
    case Unit.MEBIBYTES:
      return displayValueAsMebibytes(value);
    case Unit.NANOSECONDS:
      return displayValueAsNanoseconds(value);
    case Unit.MICROSECONDS:
      return displayValueAsMicroseconds(value);
    case Unit.MILLISECONDS:
      return displayValueAsMilliseconds(value);
    case Unit.SECONDS:
      return displayValueAsSeconds(value);
  }
  return displayValueAsCount(value);
}

// Base class for all of the flamegraph nodes, responsible for rendering.
abstract class FlamegraphNodeBase {
  delegate: FlamegraphNodeDelegate;

  name: string;
  // The value associated with this node (as opposed to the accumulated value of
  // this node and all of its children.
  valueSelf: number;
  // The total value (covering node and its children).
  valueTotal: number;
  children: FlamegraphNodeBase[];

  constructor(
      delegate: FlamegraphNodeDelegate, name: string, valueSelf: number,
      children: FlamegraphNodeBase[]) {
    this.delegate = delegate;
    this.name = name;
    this.valueSelf = valueSelf;
    this.children = children;

    this.valueTotal = valueSelf;
    for (const child of this.children) {
      this.valueTotal += child.valueTotal;
    }

    this.children.sort((a, b) => b.valueTotal - a.valueTotal);
  }

  * render(width: number, x: number, y: number): Generator<m.Child> {
    const text: m.Child = this.isTextBold() ? m('b', this.name) : this.name;
    yield m(
        'g',
        {
          width: `${width.toFixed(2)}%`,
          height: NODE_HEIGHT,
          style: `transform: translate(${x}%, ${y}px)`,
          display: 'inline-block',
          onclick: () => {
            this.delegate.onFocusChanged(this.focus());
          },
          onmouseenter: (e: PerfettoMouseEvent) => {
            console.log(`mouseenter: ${this.name} ${e.layerX} ${e.layerY}`);
          },
          onmouseleave: () => {
            console.log(`mouseleave: ${this.name}`);
          },
        },
        m('rect', {
          x: 0.25,
          y: 0.25,
          width: `calc(${width.toFixed(2)}% - 0.5px)`,
          height: NODE_HEIGHT - 0.5,
          fill: this.getColor(),
          display: 'inline-block',
        }),
        m('foreignObject',
          {
            width: `${width.toFixed(2)}%`,
            height: NODE_HEIGHT,
          },
          m('div.flamegraph-cell',
            {
              xmlns: 'http://www.w3.org/1999/xhtml',
            },
            text)));

    let currentX = x;
    for (const child of this.children) {
      const childWidth = (child.valueTotal / this.valueTotal) * width;
      yield* child.render(childWidth, currentX, y + NODE_HEIGHT);
      currentX += childWidth;
    }
  }

  abstract getColor(): string;

  // Returns a new root node for the flamegraph generated by clicking on this
  // node.
  abstract focus(): FlamegraphNodeBase;

  isTextBold(): boolean {
    return false;
  }

  getDepth() {
    let maxChildDepth = 0;
    for (const child of this.children) {
      maxChildDepth = Math.max(maxChildDepth, child.getDepth());
    }
    return maxChildDepth + 1;
  }
}

// Class represending a regular, non-focused node.
class FlamegraphNode extends FlamegraphNodeBase {
  parent?: FlamegraphNode;
  colorHue: number;

  constructor(
      delegate: FlamegraphNodeDelegate, name: string, valueSelf: number,
      children: FlamegraphNode[]) {
    super(delegate, name, valueSelf, children);
    for (const child of children) {
      child.parent = this;
    }

    this.colorHue = computeColorHue(this.name);
  }

  root(): FlamegraphNode {
    if (!this.parent) return this;
    return this.parent.root();
  }

  isRoot(): boolean {
    return !this.parent;
  }

  focus(): FlamegraphNodeBase {
    if (this.isRoot()) {
      return this;
    }
    return FocusedFlamegraphNode.focusNode(this);
  }

  getColor(): string {
    return computeColor(this.colorHue, 'REGULAR');
  }
}

type FocusedFlamegraphNodeType = 'FOCUSED'|'PARENT';

class FocusedFlamegraphNode extends FlamegraphNodeBase {
  originalNode: FlamegraphNode;
  type: FocusedFlamegraphNodeType;

  private constructor(
      delegate: FlamegraphNodeDelegate, name: string, valueSelf: number,
      children: FlamegraphNodeBase[], originalNode: FlamegraphNode,
      type: FocusedFlamegraphNodeType) {
    super(delegate, name, valueSelf, children);
    this.originalNode = originalNode;
    this.type = type;
  }

  static focusNode(node: FlamegraphNode): FocusedFlamegraphNode {
    const percent =
        (100. * node.valueTotal / node.root().valueTotal).toFixed(2);
    const value = displayValue(node.valueTotal, node.delegate.unit);
    const name = `${node.name} ${value} (${percent}%)`;
    let originalNode = node;
    let newNode = new FocusedFlamegraphNode(
        node.delegate, name, node.valueSelf, node.children, node, 'FOCUSED');
    while (originalNode.parent) {
      originalNode = originalNode.parent;
      newNode = new FocusedFlamegraphNode(
          node.delegate,
          originalNode.name,
          0,
          [newNode],
          originalNode,
          'PARENT');
    }
    return newNode;
  }

  getColor(): string {
    return computeColor(
        this.originalNode.colorHue,
        this.type === 'FOCUSED' ? 'REGULAR' : 'DIMMED');
  }

  isTextBold(): boolean {
    return this.type === 'FOCUSED';
  }

  focus(): FlamegraphNodeBase {
    return this.originalNode.focus();
  }
}

function createNode(
    delegate: FlamegraphNodeDelegate,
    node: RawFlamegraphData.INode,
    metricIndex: number): FlamegraphNode {
  const children: FlamegraphNode[] = [];
  if (node.children) {
    for (const child of node.children) {
      children.push(createNode(delegate, child, metricIndex));
    }
  }
  const value = node.selfValues ? node.selfValues[metricIndex] : 0;
  return new FlamegraphNode(
      delegate, node.name || '', value ? value : 0, children);
}

export class FlamegraphV2 implements FlamegraphNodeDelegate {
  private root: FlamegraphNodeBase;
  unit: RawFlamegraphData.Metric.Unit = RawFlamegraphData.Metric.Unit.BYTES;

  constructor(data: RawFlamegraphData, metricIndex: number) {
    const rootChildren: FlamegraphNode[] = [];

    if (data.root && data.root.children) {
      for (const child of data.root.children) {
        rootChildren.push(createNode(this, child, metricIndex));
      }
    }

    const rootValue = rootChildren.map((child) => child.valueTotal)
                          .reduce((a, b) => a + b, 0);
    this.root = new FlamegraphNode(
        this, displayValue(rootValue, this.unit), 0, rootChildren);
  }

  onFocusChanged(root: FlamegraphNodeBase): void {
    this.root = root;
    globals.rafScheduler.scheduleFullRedraw();
  }

  render() {
    const children: m.Child[] = [];
    for (const child of this.root.render(100., 0, 0)) {
      children.push(child);
    }
    return m(
        'svg',
        {
          width: '100%',
          height: NODE_HEIGHT * this.root.getDepth(),
        },
        children);
  }

  getHeight() {
    return this.root.getDepth() * NODE_HEIGHT;
  }
}
