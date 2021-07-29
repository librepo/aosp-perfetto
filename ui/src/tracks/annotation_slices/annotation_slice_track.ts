import {Actions} from '../../common/actions';
import {globals} from '../../frontend/globals';
import {NewTrackArgs} from '../../frontend/track';
import {trackRegistry} from '../../frontend/track_registry';
import {Slice} from '../slice_track_common/base_slice_track';
import {
  NamedSliceTrack,
  NamedSliceTrackTypes
} from '../slice_track_common/named_slice_track';

import {
  ANNOTATION_SLICE_TRACK_KIND,
  AnnotationSliceTrackConfig
} from './common';

interface AnnotationSliceTrackTypes extends NamedSliceTrackTypes {
  config: AnnotationSliceTrackConfig;
}

export class AnnotationSliceTrack extends
    NamedSliceTrack<AnnotationSliceTrackTypes> {
  static readonly kind: string = ANNOTATION_SLICE_TRACK_KIND;
  static create(args: NewTrackArgs) {
    return new AnnotationSliceTrack(args.trackId);
  }

  constructor(trackId: string) {
    super(trackId);
  }

  async initSqlTable(tableName: string): Promise<void> {
    const sql = `create view ${tableName} as
    select ts, dur, id, depth, ifnull(name, '') as name
    from annotation_slice where track_id = ${this.config.sqlTrackId}`;
    await this.engine.queryV2(sql);
  }


  onSliceClick(slice: Slice) {
    globals.makeSelection(Actions.selectChromeSlice({
      id: slice.id,
      trackId: this.trackId,
      table: 'annotation',
    }));
  }
}

trackRegistry.register(AnnotationSliceTrack);
