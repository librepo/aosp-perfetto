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

import * as m from 'mithril';

import {assertExists} from '../base/logging';
import {perfetto} from '../gen/protos';
import {copyToClipboard} from './clipboard';
import {displayValue, Unit} from './display_value';

import {PerfettoMouseEvent} from './events';
import {globals} from './globals';

import RawFlamegraphData = perfetto.protos.FlamegraphData;

// Height of one 'row' on the flame chart including 1px of whitespace
// below the box.
const NODE_HEIGHT = 20;

// Minimal cell width to display text.
const TEXT_DISPLAY_WIDTH_CUTOFF = 15;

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

/*
interface FlamegraphNodeDelegate {
  onFocusChanged(root: FlamegraphNodeBase): void;

  unit: Unit;
}

function FromFlamegraphUnit(unit: RawFlamegraphData.Metric.Unit): Unit {
  switch (unit) {
    case RawFlamegraphData.Metric.Unit.BYTES:
      return Unit.Bytes;
    case RawFlamegraphData.Metric.Unit.KIBIBYTES:
      return Unit.Kibibytes;
    case RawFlamegraphData.Metric.Unit.MEBIBYTES:
      return Unit.Mebibytes;
    case RawFlamegraphData.Metric.Unit.NANOSECONDS:
      return Unit.Nanoseconds;
    case RawFlamegraphData.Metric.Unit.MICROSECONDS:
      return Unit.Microseconds;
    case RawFlamegraphData.Metric.Unit.MILLISECONDS:
      return Unit.Milliseconds;
    case RawFlamegraphData.Metric.Unit.SECONDS:
      return Unit.Seconds;
  }
  return Unit.Count;
}
*/

// FlamegraphDataNodes represent the raw data consituting the flamegraph:
// the tree with N metric values in each node.
class FlamegraphDataNode {
  name: string;
  colorHue: number;

  valuesSelf: number[];
  children: FlamegraphDataNode[];

  constructor(
      name: string, valuesSelf: number[], children: FlamegraphDataNode[]) {
    this.name = name;
    this.colorHue = computeColorHue(name);
    this.valuesSelf = valuesSelf;
    this.children = children;
  }
}

export class FlamegraphData {
  root: FlamegraphDataNode;

  constructor(root: FlamegraphDataNode) {
    this.root = root;
  }
}

interface RenderCellParams {
  text: string;
  color: string;
  width: number;
  x: number;
  y: number;
  onclick: () => void;
  onmouseenter: (x: number, y: number) => void;
  onmouseleave: () => void;
  isBold?: boolean;
}

function renderCell(params: RenderCellParams): m.Child {
  const text = params.isBold ? m('b', params.text) : params.text;
  return m(
      'g',
      {
        width: `${params.width}`,
        height: NODE_HEIGHT,
        style: `transform: translate(${params.x}px, ${params.y}px)`,
        display: 'inline-block',
        onclick: params.onclick,
        onmouseenter: (e: PerfettoMouseEvent) => {
          console.log(`mouseenter: ${params.text} ${e.layerX} ${e.layerY}`);
          params.onmouseenter(e.layerX, e.layerY);
        },
        onmouseleave: () => {
          console.log(`mouseleave: ${params.text}`);
          // params.onmouseleave();
        }
      },
      m('rect', {
        x: 0.25,
        y: 0.25,
        width: `${params.width - 0.5}px`,
        height: `${NODE_HEIGHT - 0.5}px`,
        fill: params.color,
        display: 'inline-block',
      }),
      params.width < TEXT_DISPLAY_WIDTH_CUTOFF ?
          null :
          m('foreignObject',
            {
              width: `${params.width}`,
              height: NODE_HEIGHT,
            },
            m('div.flamegraph-cell',
              {
                xmlns: 'http://www.w3.org/1999/xhtml',
              },
              text)));
}

interface Popup {
  node: FlamegraphOverlayNode;
  layerX: number;
  layerY: number;
}

interface FlamegraphOverlayNodeDelegate {
  setFocus: (node?: FlamegraphOverlayNode) => void;
  setPopup: (popup?: Popup) => void;
}

class RenderContext {
  constructor(unit: Unit, totalValue: number) {
    this.unit = unit;
    this.totalValue = totalValue;
  }

  readonly unit: Unit;
  readonly totalValue: number;

  cells: m.Child[] = [];
  maxDepth: number = 0;

  add(node: m.Child, depth: number) {
    this.cells.push(node);
    this.maxDepth = Math.max(this.maxDepth, depth);
  }
}

// FlamegraphOverlayNode represent an overlay on top of the raw flamegraph data
// which can be shown to the user, consisting of the selected metric plus
// filters.
class FlamegraphOverlayNode {
  delegate: FlamegraphOverlayNodeDelegate;
  data: FlamegraphDataNode;
  children: FlamegraphOverlayNode[];
  valueSelf: number;
  valueTotal: number;

  parent?: FlamegraphOverlayNode;
  depth: number;
  height: number;

  constructor(
      delegate: FlamegraphOverlayNodeDelegate, data: FlamegraphDataNode,
      valueSelf: number, children: FlamegraphOverlayNode[], height: number) {
    this.delegate = delegate;
    this.data = data;
    this.valueSelf = valueSelf;
    this.children = children;
    this.height = height;

    this.depth = 0;
    this.valueTotal = valueSelf;
    for (const child of this.children) {
      this.valueTotal += child.valueTotal;
      child.parent = this;
      this.depth = Math.max(child.depth + 1, this.depth);
    }
  }

  renderAsFocusedParent(
      width: number, x: number, y: number, context: RenderContext) {
    this.renderSelf(width, x, y, context, {highlight: 'DIMMED'});
  }

  renderAsFocused(width: number, x: number, y: number, context: RenderContext) {
    this.renderSelf(width, x, y, context, {isBold: true, showValue: true});
    this.renderChildren(width, x, y + NODE_HEIGHT, context);
  }

  renderSubtree(width: number, x: number, y: number, context: RenderContext) {
    this.renderSelf(width, x, y, context);
    this.renderChildren(width, x, y + NODE_HEIGHT, context);
  }

  private renderSelf(
      width: number, x: number, y: number, context: RenderContext, params?: {
        highlight?: HighlightStatus,
        isBold?: boolean,
        showValue?: boolean,
      }) {
    const value = displayValue(this.valueTotal, context.unit);
    const percent = (100. * this.valueTotal / context.totalValue).toFixed(2);
    const text = params?.showValue ?
        `${this.data.name} ${value} (${percent}%)` :
        this.data.name;
    context.add(
        renderCell({
          width,
          x,
          y,
          text: text,
          color:
              computeColor(this.data.colorHue, params?.highlight || 'REGULAR'),
          onclick: () => {
            if (this.parent) {
              this.delegate.setFocus(this);
            } else {
              this.delegate.setFocus(undefined);
            }
          },
          onmouseenter: (layerX: number, _layerY: number) => {
            this.delegate.setPopup({
              layerX: layerX,
              layerY: y + NODE_HEIGHT,
              node: this,
            });
          },
          onmouseleave: () => {
            this.delegate.setPopup(undefined);
          },
          isBold: params?.isBold,
        }),
        this.depth);
  }

  private renderChildren(
      width: number, x: number, y: number, context: RenderContext) {
    let currentX = x;
    for (const child of this.children) {
      const childWidth =
          Math.floor((child.valueTotal / this.valueTotal) * width);
      if (childWidth > 0) {
        child.renderSubtree(childWidth, currentX, y, context);
      }
      currentX += childWidth;
    }
  }
}

function createOverlay(
    delegate: FlamegraphOverlayNodeDelegate,
    node: FlamegraphDataNode,
    metricIndex: number,
    height: number): FlamegraphOverlayNode {
  const children = [];
  for (const child of node.children) {
    children.push(createOverlay(delegate, child, metricIndex, height + 1));
  }
  children.sort((a, b) => b.valueTotal - a.valueTotal);
  return new FlamegraphOverlayNode(
      delegate, node, node.valuesSelf[metricIndex], children, height);
}

export interface FlamegraphState {
  metricIndex?: number;
  overlayRoot?: FlamegraphOverlayNode;
  focusedNode?: FlamegraphOverlayNode;
  popup?: Popup;
}

export interface FlamegraphAttrs {
  data: FlamegraphData;
  state: FlamegraphState;
}

export class Flamegraph implements m.ClassComponent<FlamegraphAttrs>,
                                   FlamegraphOverlayNodeDelegate {
  width?: number;
  state: FlamegraphState;
  data: FlamegraphData;

  constructor(vnode: m.Vnode<FlamegraphAttrs>) {
    this.state = vnode.attrs.state;
    this.data = vnode.attrs.data;

    if (!this.state.metricIndex) {
      this.state.metricIndex = 0;
      this.state.overlayRoot = undefined;
      this.state.focusedNode = undefined;
    }
    if (!this.state.overlayRoot) {
      this.state.overlayRoot =
          createOverlay(this, this.data.root, this.state.metricIndex, 0);
    }
  }

  setFocus(node?: FlamegraphOverlayNode) {
    this.state.focusedNode = node;
    globals.rafScheduler.scheduleFullRedraw();
  }

  setPopup(popup?: Popup) {
    this.state.popup = popup;
    globals.rafScheduler.scheduleFullRedraw();
  }

  oncreate(vnode: m.VnodeDOM<FlamegraphAttrs>) {
    this.width = vnode.dom.getBoundingClientRect().width;
    globals.rafScheduler.scheduleFullRedraw();
  }

  onupdate(vnode: m.VnodeDOM<FlamegraphAttrs>) {
    console.log(`onupdate, width: ${vnode.dom.getBoundingClientRect().width}`);
    if (this.width !== vnode.dom.getBoundingClientRect().width) {
      this.width = vnode.dom.getBoundingClientRect().width;
      globals.rafScheduler.scheduleFullRedraw();
    }
  }

  renderPopup(unit: Unit, overallTotalValue: number): m.Child|null {
    if (!this.state.popup) return null;
    const node = this.state.popup.node;

    const renderValue =
        (name: string, value: number) => {
          const percentage = (100. * value / overallTotalValue).toFixed(2);
          return m(
              'div',
              m('b', `${name}: `),
              `${displayValue(value, unit)} (${percentage}%)`);
        }

    return m(
        'div.flamegraph-popup',
        {
          style: {
            'max-width': `${this.width}px`,
            'left': `${this.state.popup.layerX}px`,
            'top': `${this.state.popup.layerY}px`,
            'position': 'absolute',
          },
        },
        m('div',
          m('b', node.data.name),
          m('button',
            {
              onclick: () => {
                copyToClipboard(node.data.name);
              }
            },
            m('i.material-icons', {}, 'content_copy'))),
        renderValue('total', node.valueTotal),
        renderValue('self', node.valueSelf));
  }

  view(): m.Children {
    if (!this.width) {
      return m('div');
    }
    // FIXME: this value should be overall total, not the value for the given
    // overlay.
    const context = new RenderContext(
        Unit.Bytes, assertExists(this.state.overlayRoot).valueTotal);
    if (this.state.focusedNode) {
      this.state.focusedNode.renderAsFocused(
          this.width, 0, this.state.focusedNode.height * NODE_HEIGHT, context);
      let node = this.state.focusedNode.parent;
      while (node) {
        node.renderAsFocusedParent(
            this.width, 0, node.height * NODE_HEIGHT, context);
        node = node.parent;
      }
    } else {
      assertExists(this.state.overlayRoot)
          .renderSubtree(this.width, 0, 0, context);
    }

    return m(
        'div',
        m('svg',
          {
            width: `${this.width}px`,
            height: NODE_HEIGHT * (context.maxDepth + 1),
          },
          context.cells),
        this.renderPopup(context.unit, context.totalValue));
  }
}

function fromFlamegraphProtoNode(node: RawFlamegraphData.INode):
    FlamegraphDataNode {
  const children: FlamegraphDataNode[] = [];
  for (const child of node.children || []) {
    children.push(fromFlamegraphProtoNode(child));
  }
  return new FlamegraphDataNode(
      node.name || '', node.selfValues || [], children);
}

export function fromFlamegraphProto(data: Uint8Array): FlamegraphData {
  const rawData = RawFlamegraphData.decode(data);
  const roots = [];
  for (const root of rawData.rootNodes) {
    roots.push(fromFlamegraphProtoNode(root));
  }
  return new FlamegraphData(new FlamegraphDataNode('', [0], roots));
}
