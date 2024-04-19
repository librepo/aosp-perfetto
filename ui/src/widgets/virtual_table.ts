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

import m from 'mithril';
import {Trash} from '../base/disposable';
import {findRef, toHTMLElement} from '../base/dom_utils';
import {Rect} from '../base/geom';
import {assertExists} from '../base/logging';
import {Style} from './common';
import {scheduleFullRedraw} from './raf';
import {VirtualScrollHelper} from './virtual_scroll_helper';

export interface VirtualTableRowData {
  id: number;
  cols: m.Children[];
  className?: string;
}
export interface VirtualTableData {
  rowOffset: number;
  data: VirtualTableRowData[];
}

export interface VirtualTableColumn {
  header: m.Children;
  width: string; // CSS width e.g. 12px or 4em
}

export interface VirtualTableAttrs {
  columns: VirtualTableColumn[];
  rowHeight: number; // Row height in px (each row must have the same height)
  numRows: number;
  data: VirtualTableData;
  onReload?: (rowOffset: number, rowCount: number) => void;
  className?: string;
  style?: Style;
  onRowHover?: (id: number) => void;
  onRowOut?: (id: number) => void;

  renderOverdrawPx?: number;
  renderTolerancePx?: number;
  loadOverdrawPx?: number;
  loadTolerancePx?: number;
}

export class VirtualTable implements m.ClassComponent<VirtualTableAttrs> {
  private readonly CONTAINER_REF = 'CONTAINER';
  private readonly SLIDER_REF = 'SLIDER';
  private readonly trash = new Trash();
  private renderBounds = {rowStart: 0, rowEnd: 0};

  view({attrs}: m.Vnode<VirtualTableAttrs>): m.Children {
    const {columns, className, numRows, rowHeight, style} = attrs;
    return m(
      '.pf-vtable',
      {className, style, ref: this.CONTAINER_REF},
      m(
        '.pf-vtable-content',
        m(
          '.pf-vtable-header',
          columns.map((col) =>
            m('.pf-vtable-data', {style: {width: col.width}}, col.header),
          ),
        ),
        m(
          '.pf-vtable-slider',
          {ref: this.SLIDER_REF, style: {height: `${rowHeight * numRows}px`}},
          m(
            '.pf-vtable-puck',
            {
              style: {
                transform: `translateY(${
                  this.renderBounds.rowStart * rowHeight
                }px)`,
              },
            },
            this.renderContent(attrs),
          ),
        ),
      ),
    );
  }

  private renderContent(attrs: VirtualTableAttrs): m.Children {
    const rows: m.ChildArray = [];
    for (
      let i = this.renderBounds.rowStart;
      i < this.renderBounds.rowEnd;
      ++i
    ) {
      rows.push(this.renderRow(attrs, i));
    }
    return rows;
  }

  private renderRow(attrs: VirtualTableAttrs, i: number): m.Children {
    const {data, rowHeight, columns, onRowHover, onRowOut} = attrs;
    if (i >= data.rowOffset && i < data.rowOffset + data.data.length) {
      // Render the row...
      const index = i - data.rowOffset;
      const rowData = data.data[index];
      return m(
        '.pf-vtable-row',
        {
          key: i,
          className: rowData.className,
          style: {height: `${rowHeight}px`},
          onmouseover: () => {
            onRowHover?.(rowData.id);
          },
          onmouseout: () => {
            onRowOut?.(rowData.id);
          },
        },
        rowData.cols.map((data, colIndex) =>
          m('.pf-vtable-data', {style: {width: columns[colIndex].width}}, data),
        ),
      );
    } else {
      // Render a placeholder div with the same height as a row but a
      // transparent background
      return m('', {key: i, style: {height: `${rowHeight}px`}});
    }
  }

  oncreate({dom, attrs}: m.VnodeDOM<VirtualTableAttrs>) {
    const {
      renderOverdrawPx = 200,
      renderTolerancePx = 100,
      loadOverdrawPx = 10_000,
      loadTolerancePx = 5_000,
    } = attrs;

    const sliderEl = toHTMLElement(assertExists(findRef(dom, this.SLIDER_REF)));
    const containerEl = assertExists(findRef(dom, this.CONTAINER_REF));
    const virtualScrollHelper = new VirtualScrollHelper(sliderEl, containerEl, [
      {
        overdrawPx: renderOverdrawPx,
        tolerancePx: renderTolerancePx,
        callback: ({top, bottom}: Rect) => {
          const rowStart = Math.floor(top / attrs.rowHeight / 2) * 2;
          const rowEnd = Math.ceil(bottom / attrs.rowHeight);
          this.renderBounds = {rowStart, rowEnd};
          scheduleFullRedraw();
        },
      },
      {
        overdrawPx: loadOverdrawPx,
        tolerancePx: loadTolerancePx,
        callback: ({top, bottom}: Rect) => {
          const rowStart = Math.floor(top / attrs.rowHeight / 2) * 2;
          const rowEnd = Math.ceil(bottom / attrs.rowHeight);
          attrs.onReload?.(rowStart, rowEnd - rowStart);
        },
      },
    ]);
    this.trash.add(virtualScrollHelper);
  }

  onremove(_: m.VnodeDOM<VirtualTableAttrs>) {
    this.trash.dispose();
  }
}
