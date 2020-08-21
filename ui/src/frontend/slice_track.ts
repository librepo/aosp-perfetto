import {TrackState} from '../common/state';
import {TrackData} from '../common/track_data';

import {globals} from './globals';
import {Track} from './track';

export interface SliceBox {
  left: number;
  right: number;
  top: number;
  bottom: number;
}

export abstract class SliceTrack<Config = {},
                                 Data extends TrackData = TrackData> extends
    Track<Config, Data> {
  constructor(trackState: TrackState) {
    super(trackState);
  }

  abstract getSliceYOffset(depth: number): number;

  abstract getSliceHeight(): number;

  abstract getSliceColorHue(sliceName: string, utid?: number): number;

  getSliceX(ts: number): number {
    return globals.frontendLocalState.timeScale.timeToPx(ts);
  }
}