// This class is used to store some information that only Track can provide
// e.g. yOffset of the slice, trackId etc.
export class PanelVisitor {}

interface TrackState {
  height: number;
  offset: number;
}

interface SliceState {
  hue: number;
  offset: number;
}

export class TrackVisitor extends PanelVisitor {
  tracksStates: Map<number, TrackState>;
  slicesStates: Map<number, SliceState>;
  globalOffset: number;

  constructor() {
    super();
    this.tracksStates = new Map<number, TrackState>();
    this.slicesStates = new Map<number, SliceState>();
    this.globalOffset = 0;
  }

  setGlobalOffset(offset: number) {
    this.globalOffset = offset;
  }

  getSliceState(sliceId: number): SliceState|undefined {
    return this.slicesStates.get(sliceId);
  }

  getTrackState(trackId: number): TrackState|undefined {
    return this.tracksStates.get(trackId);
  }

  registerTrack(trackId: number, height: number) {
    this.tracksStates.set(trackId, {offset: this.globalOffset, height});
  }

  registerSlice(sliceId: number, offset: number, hue: number) {
    this.slicesStates.set(sliceId, {offset, hue});
  }

  reset() {
    this.tracksStates = new Map<number, TrackState>();
    this.slicesStates = new Map<number, SliceState>();
  }
}