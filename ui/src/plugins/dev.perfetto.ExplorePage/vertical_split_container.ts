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
import {DisposableStack} from '../../base/disposable_stack';
import {DragGestureHandler} from '../../base/drag_gesture_handler';
import {assertExists} from '../../base/logging';

interface VerticalSplitContainerAttrs {
  leftPane: m.Children;
  rightPane: m.Children;
}

export class VerticalSplitContainer
  implements m.ClassComponent<VerticalSplitContainerAttrs>
{
  private trash = new DisposableStack();

  oncreate({dom}: m.VnodeDOM<VerticalSplitContainerAttrs, this>) {
    let initialWidth = 0;
    this.trash.use(
      new DragGestureHandler(
        assertExists(dom.querySelector('.resize-handler')) as HTMLElement,
        /* onDrag */
        (x, _y) => ((dom as HTMLElement).style.width = `${initialWidth + x}px`),
        /* onDragStarted */
        () => (initialWidth = dom.clientWidth),
        /* onDragFinished */
        () => {},
      ),
    );
  }

  onremove(): void {
    this.trash.dispose();
  }

  view({attrs}: m.VnodeDOM<VerticalSplitContainerAttrs, this>) {
    return m(
      '.vertical-split-container',
      m('.left-pane', attrs.leftPane, m('.resize-handler')),
      m('.right-pane', attrs.rightPane),
    );
  }
}
