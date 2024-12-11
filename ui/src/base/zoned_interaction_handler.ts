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

/**
 * This module provides an extensible, declarative interaction manager for
 * handling high level mouse and keyboard interactions within an HTML element,
 * using zones to define areas with different configurations.
 *
 * It supports:
 * - Specifying a list of zones, which can specify their own mouse event
 *   handlers.
 * - Changing the cursor when hovering over a zone.
 * - High level drag event handlers with customizable drag thresholds, 'while
 *   dragging' cursors and keyboard modifiers.
 * - Click event handlers, which integrate nicely with drag events (i.e. failed
 *   drag events turn into clicks).
 * - Mouse wheel events.
 *
 * How it works:
 *
 * For events that fire on the given target element, the list of zones is
 * searched from top to bottom until a zone that handles that event is found.
 *
 * The list of zones is declarative, and is designed to be updated frequently
 * i.e. every frame. This means that long running events such as drags can be
 * can outlive the a single update cycle. Each zone must specify an id which is
 * a unique string used to link up the new zones with ongoing drag events, and
 * thus use the new callbacks. This is important as new callbacks might capture
 * different data.
 */

import {removeFalsyValues} from './array_utils';
import {DisposableStack} from './disposable_stack';
import {bindEventListener, CSSCursor} from './dom_utils';
import {Point2D, Rect2D, Size2D, Vector2D} from './geom';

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
}

export interface ClickEvent {
  readonly position: Vector2D;
}

export interface InteractionWheelEvent {
  readonly position: Vector2D;
  readonly deltaX: number;
  readonly deltaY: number;
  readonly domEvent: WheelEvent;
}

export interface DragConfig {
  // Optional: Switch to this cursor while dragging.
  readonly cursorWhileDragging?: CSSCursor;

  // The minimum distance the mouse must move before a drag is triggered.
  // Default: 0 - drags start instantly.
  readonly minDistance?: number;

  // Optional: Called whenever the mouse is moved during a drag event.
  onDrag?(e: DragEvent, element: HTMLElement): void;

  // Optional: Called when the mouse button is released and the drag is complete.
  onDragEnd?(e: DragEvent, element: HTMLElement): void;
}

export interface Zone {
  // Unique ID for this zone. This is used to coordinate long events such as
  // drag event callbacks between update cycles.
  readonly id: string;

  // The area occupied by this zone.
  readonly area: Point2D & Size2D;

  // Optional: Which cursor to change the mouse to when hovering over this zone.
  readonly cursor?: CSSCursor;

  // Optional: If present, this keyboard modifier must be held otherwise this
  // zone is effectively invisible to interactions.
  readonly keyModifier?: 'shift';

  // Optional: If present, this zone will respond to drag events.
  readonly drag?: DragConfig;

  // Optional: If present, this function will be called when this zone is
  // clicked on.
  onClick?(e: ClickEvent): void;

  // Optional: If present, this function will be called when the wheel is
  // scrolled while hovering over this zone.
  onWheel?(e: InteractionWheelEvent): void;
}

interface InProgressDrag {
  readonly zoneId: string;
  readonly startingMousePosition: Vector2D;
  currentMousePosition: Vector2D;
  previouslyNotifiedPosition: Vector2D;
}

export class ZonedInteractionHandler implements Disposable {
  private readonly trash = new DisposableStack();
  private currentMousePosition?: Point2D;
  private zones?: ReadonlyArray<Zone>;
  private currentDrag?: InProgressDrag;
  private shiftHeld = false;

  constructor(private readonly target: HTMLElement) {
    this.setupEventListeners();
  }

  [Symbol.dispose](): void {
    this.trash.dispose();
  }

  /**
   * Update the list of zones and their configurations. Each zone is processed
   * from the start to the end of the list, so zones which appear earlier in the
   * list will be chosen before those later in the list.
   *
   * Zones can be falsy, which allows the simple conditional zones to be defined
   * using short circuits, similar to mithril. Falsy zones are simply ignored.
   *
   * @param zones - The list of zones to configure interactions areas and their
   * configurations.
   */
  update(zones: ReadonlyArray<Zone | false | undefined | null>): void {
    this.zones = removeFalsyValues(zones);
    this.updateCursor();
  }

  private setupEventListeners() {
    this.bindEventListener(
      this.target,
      'mousedown',
      this.handleMouseDown.bind(this),
    );
    this.bindEventListener(
      document,
      'mousemove',
      this.handleMouseMove.bind(this),
    );
    this.bindEventListener(document, 'mouseup', this.handleMouseUp.bind(this));
    this.bindEventListener(document, 'keydown', this.handleKeyDown.bind(this));
    this.bindEventListener(document, 'keyup', this.handleKeyUp.bind(this));
    this.bindEventListener(this.target, 'wheel', this.handleWheel.bind(this));
  }

  // Binds an event listener to a DOM element and adds it to the trash
  private bindEventListener<K extends keyof HTMLElementEventMap>(
    element: EventTarget,
    event: K,
    handler: (event: HTMLElementEventMap[K]) => void,
  ) {
    this.trash.use(bindEventListener(element, event, handler));
  }

  private handleMouseDown(e: MouseEvent) {
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      this.target.getBoundingClientRect(),
    );
    const zones = this.hitTestZones(mousePosition);
    const zone = zones.find((o) => o.drag !== undefined);
    if (zone) {
      this.currentDrag = {
        zoneId: zone.id,
        startingMousePosition: mousePosition,
        currentMousePosition: mousePosition,
        previouslyNotifiedPosition: mousePosition,
      };
      this.updateCursor();
    }
  }

  private handleMouseMove(e: MouseEvent) {
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      this.target.getBoundingClientRect(),
    );
    this.currentMousePosition = mousePosition;
    this.updateCursor();

    const currentDrag = this.currentDrag;
    if (currentDrag) {
      currentDrag.currentMousePosition = mousePosition;
      const delta = currentDrag.startingMousePosition.sub(mousePosition);
      const dragConfig = this.zones?.find(
        ({id}) => currentDrag?.zoneId === id,
      )?.drag;
      if (
        dragConfig &&
        delta.manhattanDistance >= (dragConfig?.minDistance ?? 0)
      ) {
        dragConfig.onDrag?.(
          {
            dragCurrent: mousePosition,
            dragStart: currentDrag.startingMousePosition,
            dragDelta: delta,
            deltaSinceLastEvent: mousePosition.sub(
              currentDrag.previouslyNotifiedPosition,
            ),
          },
          this.target,
        );
        currentDrag.previouslyNotifiedPosition = mousePosition;
      }
    }
  }

  private handleMouseUp(e: MouseEvent) {
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      this.target.getBoundingClientRect(),
    );

    const currentDrag = this.currentDrag;

    if (currentDrag) {
      const delta = currentDrag.startingMousePosition.sub(mousePosition);
      const dragConfig = this.zones?.find(
        ({id}) => currentDrag?.zoneId === id,
      )?.drag;
      if (
        dragConfig &&
        delta.manhattanDistance >= (dragConfig?.minDistance ?? 0)
      ) {
        this.handleDrag(this.target, currentDrag, mousePosition, e, dragConfig);
      } else {
        this.handleClick(this.target, e);
      }

      this.currentDrag = undefined;
      this.updateCursor();
    } else {
      this.handleClick(this.target, e);
    }
  }

  private handleKeyDown(e: KeyboardEvent) {
    this.shiftHeld = e.shiftKey;
    this.updateCursor();
  }

  private handleKeyUp(e: KeyboardEvent) {
    this.shiftHeld = e.shiftKey;
    this.updateCursor();
  }

  private handleWheel(e: WheelEvent) {
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      this.target.getBoundingClientRect(),
    );
    const zones = this.hitTestZones(mousePosition);
    for (const zone of zones) {
      if (zone.onWheel) {
        zone.onWheel({
          position: mousePosition,
          deltaX: e.deltaX,
          deltaY: e.deltaY,
          domEvent: e,
        });
        return;
      }
    }
  }

  private handleDrag(
    element: HTMLElement,
    currentDrag: InProgressDrag,
    x: Vector2D,
    e: MouseEvent,
    dragConfig: DragConfig,
  ) {
    // Update the current position
    currentDrag.currentMousePosition = x;

    const dragEvent: DragEvent = {
      dragStart: currentDrag.startingMousePosition,
      dragCurrent: x,
      dragDelta: new Vector2D({x: e.movementX, y: e.movementY}),
      deltaSinceLastEvent: new Vector2D({x: e.movementX, y: e.movementY}),
    };

    dragConfig.onDragEnd?.(dragEvent, element);
  }

  private handleClick(element: HTMLElement, e: MouseEvent) {
    const mousePositionClient = new Vector2D({x: e.clientX, y: e.clientY});
    const mousePosition = mousePositionClient.sub(
      element.getBoundingClientRect(),
    );
    const zones = this.hitTestZones(mousePosition);
    const onclick = zones.find((o) => o.onClick !== undefined)?.onClick;
    onclick?.({position: mousePosition});
  }

  private updateCursor() {
    // If a drag is ongoing, use the drag cursor if one if set
    const drag = this.currentDrag;
    if (drag) {
      const dragDelta = drag.currentMousePosition.sub(
        drag.startingMousePosition,
      );
      const dragConfig = this.zones?.find(({id}) => drag.zoneId === id)?.drag;
      if (
        dragConfig &&
        dragDelta.manhattanDistance >= (dragConfig.minDistance ?? 0)
      ) {
        if (dragConfig.cursorWhileDragging) {
          this.target.style.cursor = dragConfig.cursorWhileDragging;
          return;
        }
      }
    }

    // Otherwise, find the hovered zone and set the cursor
    if (this.currentMousePosition) {
      const zones = this.hitTestZones(this.currentMousePosition);
      // Find the first defined cursor
      const cursor = zones.find((o) => o.cursor !== undefined)?.cursor;
      this.target.style.cursor = cursor ?? 'default';
    }
  }

  // Find zones that collide with point x
  private hitTestZones(x: Point2D): ReadonlyArray<Zone> {
    const collidingZones: Zone[] = [];
    for (const zone of this.zones ?? []) {
      const rect = Rect2D.fromPointAndSize(zone.area);
      if (rect.containsPoint(x) && (!zone.keyModifier || this.shiftHeld)) {
        collidingZones.push(zone);
      }
    }
    return collidingZones;
  }
}
