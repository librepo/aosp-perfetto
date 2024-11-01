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

import {removeFalsyValues} from '../base/array_utils';
import {DisposableStack} from '../base/disposable_stack';
import {Size2D, Point2D, Vector2D} from '../base/geom';
import {canvasClip, canvasSave} from '../base/canvas_utils';

export interface DragEvent {
  // The location of the mouse at the start of the drag action.
  readonly dragStart: Vector2D;

  // The location of the mouse currently.
  readonly dragCurrent: Vector2D;

  // The amount the mouse has moved by duration the drag.
  // I.e. currentMousePosition - startingMousePosition
  readonly dragDelta: Vector2D;

  // The amount the mouse have moved by since the last drag event.
  readonly deltaSinceLastEvent: Vector2D;

  // False if the drag is ongoing, true if the drag has finished.
  readonly isFinal: boolean;
}

export interface DragConfig {
  // Switch to this cursor while dragging.
  readonly cursor?: string;

  // Callback which is called every time the mouse moves during a drag.
  callback?(e: DragEvent, element: HTMLElement): void;

  // The minimum distance of drag that triggers a drag
  minDistance?: number;
}

// Defined a node in the tree
export interface Shape2D {
  // Tree props
  readonly children?: ReadonlyArray<Shape2D | false | undefined | null>;

  // Render props
  render?(ctx: CanvasRenderingContext2D, size: Size2D): void;
  readonly clip?: boolean;

  // Geometric props
  readonly position: Point2D;
  readonly size: Size2D;

  // Style
  readonly cursor?: string;

  // Event callbacks
  readonly ondrag?: DragConfig;
  readonly onclick?: () => void;
}

export function shape(
  props: Shape2D,
  ...children: ReadonlyArray<Shape2D | false | undefined | null>
): Shape2D {
  return {
    ...props,
    children,
  };
}

interface InProgressDrag {
  readonly config?: DragConfig;
  readonly startingMousePosition: Vector2D;
  currentMousePosition: Vector2D;
  previouslyNotifiedPosition: Vector2D;
}

export class DeclarativeCanvasRenderer implements Disposable {
  private readonly trash = new DisposableStack();
  private currentMousePosition?: Point2D;
  private scene?: Shape2D;
  private currentDrag?: InProgressDrag;

  constructor(private element: HTMLElement) {
    const onMouseDown = (e: MouseEvent) => {
      const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
      const mousePosition = mousePositionClient.sub(
        element.getBoundingClientRect(),
      );
      const shapes = this.hitTestShapes(mousePosition);
      const dragConfig = shapes.find((o) => o.ondrag !== undefined)?.ondrag;
      // Lock the candidate drag in
      this.currentDrag = {
        config: dragConfig,
        startingMousePosition: mousePosition,
        currentMousePosition: mousePosition,
        previouslyNotifiedPosition: mousePosition,
      };
      this.updateCursor();
    };
    element.addEventListener('mousedown', onMouseDown);
    this.trash.defer(() => {
      element.removeEventListener('mousedown', onMouseDown);
    });

    const onMouseMove = (e: MouseEvent) => {
      // Find offset WRT the target element
      const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
      const mousePosition = mousePositionClient.sub(
        element.getBoundingClientRect(),
      );
      this.currentMousePosition = mousePosition;
      this.updateCursor();

      if (this.currentDrag) {
        this.currentDrag.currentMousePosition = mousePosition;
        const delta = this.currentDrag.startingMousePosition.sub(mousePosition);
        const dragConfig = this.currentDrag.config;
        if (
          dragConfig &&
          delta.manhattanDistance >= (dragConfig?.minDistance ?? 0)
        ) {
          dragConfig.callback?.(
            {
              dragCurrent: mousePosition,
              dragStart: this.currentDrag.startingMousePosition,
              dragDelta: delta,
              deltaSinceLastEvent: mousePosition.sub(
                this.currentDrag.previouslyNotifiedPosition,
              ),
              isFinal: false,
            },
            element,
          );
          this.currentDrag.previouslyNotifiedPosition = mousePosition;
        }
      }
    };
    document.addEventListener('mousemove', onMouseMove);
    this.trash.defer(() => {
      document.removeEventListener('mousemove', onMouseMove);
    });

    const onMouseUp = (e: MouseEvent) => {
      // Find offset WRT the target element
      const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
      const mousePosition = mousePositionClient.sub(
        element.getBoundingClientRect(),
      );

      if (this.currentDrag) {
        const delta = this.currentDrag.startingMousePosition.sub(mousePosition);
        const dragConfig = this.currentDrag.config;
        if (
          dragConfig &&
          delta.manhattanDistance >= (dragConfig?.minDistance ?? 0)
        ) {
          this.handleDrag(element, this.currentDrag, mousePosition, e);
        } else {
          this.handleClick(element, e);
        }

        this.currentDrag = undefined;
        this.updateCursor();
      }
    };
    document.addEventListener('mouseup', onMouseUp);
    this.trash.defer(() => {
      document.removeEventListener('mouseup', onMouseUp);
    });
  }

  private handleDrag(
    element: HTMLElement,
    currentDrag: InProgressDrag,
    x: Vector2D,
    e: MouseEvent,
  ) {
    // Update the current position
    currentDrag.currentMousePosition = x;

    const dragEvent: DragEvent = {
      dragStart: currentDrag.startingMousePosition,
      dragCurrent: x,
      dragDelta: new Vector2D({x: e.movementX, y: e.movementY}),
      deltaSinceLastEvent: new Vector2D({x: e.movementX, y: e.movementY}),
      isFinal: true,
    };

    currentDrag.config?.callback?.(dragEvent, element);
  }

  private handleClick(element: HTMLElement, e: MouseEvent) {
    // This is a click
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      element.getBoundingClientRect(),
    );
    const shapes = this.hitTestShapes(mousePosition);
    const onclick = shapes.find((o) => o.onclick !== undefined)?.onclick;
    onclick?.();
  }

  render(
    ctx: CanvasRenderingContext2D,
    size: Size2D,
    ...shapes: ReadonlyArray<Shape2D | false | undefined | null>
  ): void {
    // Store the scene in order to react to events later
    this.scene = {
      position: {x: 0, y: 0},
      size,
      children: shapes,
    };
    renderShape(ctx, this.scene);
    this.updateCursor();
  }

  private updateCursor(): void {
    // If a drag is ongoing, use the drag cursor if one if set
    if (this.currentDrag) {
      const drag = this.currentDrag;
      const dragDelta = drag.currentMousePosition.sub(
        drag.startingMousePosition,
      );
      if (dragDelta.manhattanDistance >= (drag.config?.minDistance ?? 0)) {
        if (drag.config?.cursor) {
          this.element.style.cursor = drag.config.cursor;
          return;
        }
      }
    }

    // Otherwise, find the hovered object and set the cursor
    if (this.currentMousePosition) {
      const objects = this.hitTestShapes(this.currentMousePosition);
      // Find the first defined cursor
      const cursor = objects.find((o) => o.cursor !== undefined)?.cursor;
      this.element.style.cursor = cursor ?? 'default';
    }
  }

  // Find shapes that collide with x
  private hitTestShapes(x: Point2D): ReadonlyArray<Shape2D> {
    // DFS to find the hovered objects
    if (this.scene) {
      return hitTestShapes(x, this.scene, []);
    }
    return [];
  }

  [Symbol.dispose](): void {
    this.trash.dispose();
  }
}

function renderShape(ctx: CanvasRenderingContext2D, shape: Shape2D): void {
  // Create a temporary saved context
  using _ = canvasSave(ctx);

  // Translate the canvas into the position of this shape
  ctx.translate(shape.position.x, shape.position.y);

  // Maybe clip
  if (shape.clip) {
    canvasClip(ctx, 0, 0, shape.size.width, shape.size.height);
  }

  // Render this shape
  shape.render?.(ctx, shape.size);

  // Render any children
  for (const child of getChildren(shape)) {
    renderShape(ctx, child);
  }
}

function hitTestShapes(
  x: Point2D,
  object: Shape2D,
  trail: Array<Shape2D>,
): ReadonlyArray<Shape2D> {
  // Iterate in reverse order, as later children are rendered on top
  for (const child of [...getChildren(object)].reverse()) {
    if (hittest(x, child)) {
      trail.unshift(child);
      return hitTestShapes(new Vector2D(x).sub(child.position), child, trail);
    }
  }
  return trail;
}

function getChildren(node: Shape2D): ReadonlyArray<Shape2D> {
  return removeFalsyValues(node.children ?? []);
}

/**
 * Test whether a point is inside an object.
 *
 * @param x - The point to test.
 * @param shape - The shape to test against.
 * @returns True if the point hits the bounding box of the object.
 */
function hittest(x: Point2D, shape: Shape2D): boolean {
  const rect = {
    left: shape.position.x,
    top: shape.position.y,
    right: shape.position.x + shape.size.width,
    bottom: shape.position.y + shape.size.height,
  };
  return (
    x.x > rect.left && x.x < rect.right && x.y > rect.top && x.y < rect.bottom
  );
}
