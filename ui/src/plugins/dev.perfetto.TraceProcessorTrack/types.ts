import {StandardGroup} from '../dev.perfetto.StandardGroups';

export type TopLevelTrackGroup =
  | 'PROCESS'
  | 'THREAD'
  | StandardGroup
  | undefined;

export interface TrackGroupSchema {
  name: string;
  expanded?: true;
}
