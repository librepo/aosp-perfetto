import {TimeScale} from '../time_scale';

export abstract class DragStrategy {
  protected timeScale: TimeScale;

  constructor(timeScale: TimeScale) {
    this.timeScale = timeScale;
  }

  abstract onDrag(x: number): void;

  abstract onDragStart(x: number, pixelBounds?: [number, number]): void;
}
