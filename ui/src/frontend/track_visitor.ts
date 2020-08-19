// This class is used to store some information that only Track can provide
// e.g. yOffset of the slice, trackId etc.
export class TrackVisitor {
  sliceOffset: Map<number, number>;  // offset of slice relative to track
  trackOffset: Map<number, number>;  // offset of track relative to absolute 0
  trackHeight: Map<number, number>;
  globalOffset: number;

  constructor() {
    this.sliceOffset = new Map<number, number>();
    this.trackOffset = new Map<number, number>();
    this.trackHeight = new Map<number, number>();
    this.globalOffset = 0;
  }

  setGlobalOffset(offset: number) {
    this.globalOffset = offset;
  }

  getOffsetForSlice(sliceId: number): number|undefined {
    return this.sliceOffset.get(sliceId);
  }

  getOffsetForTrack(trackId: number): number|undefined {
    return this.trackOffset.get(trackId);
  }

  getHeightForTrack(trackId: number): number|undefined {
    return this.trackHeight.get(trackId);
  }

  registerTrack(trackId: number, trackHeight: number) {
    this.trackOffset.set(trackId, this.globalOffset);
    this.trackHeight.set(trackId, trackHeight);
  }

  setSliceOffset(sliceId: number, offset: number) {
    this.sliceOffset.set(sliceId, offset);
  }

  reset() {
    this.sliceOffset = new Map<number, number>();
    this.trackOffset = new Map<number, number>();
    this.trackHeight = new Map<number, number>();
  }
}