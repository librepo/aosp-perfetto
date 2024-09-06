import {time} from '../base/time';

export interface JumpToArgs {
  // Given a start and end timestamp (in ns), move the viewport to center this
  //  range and zoom if necessary:
  //  - If [viewPercentage] is specified, the viewport will be zoomed so that
  //    the given time range takes up this percentage of the viewport.
  //  The following scenarios assume [viewPercentage] is undefined.
  //  - If the new range is more than 50% of the viewport, zoom out to a level
  //  where
  //    the range is 1/5 of the viewport.
  //  - If the new range is already centered, update the zoom level for the
  //  viewport
  //    to cover 1/5 of the viewport.
  //  - Otherwise, preserve the zoom range.
  //
  time?: {
    start: time;
    end?: time;
    viewPercentage?: number;
  };
  // Find the track with a given uri in the current workspace and scroll it into
  // view. Iftrack is nested inside a track group, scroll to that track group
  // instead. If `expandGroup` == true, open the track group and scroll to the
  // track.
  track?: {
    uri: string;
    expandGroup?: boolean;
  };
}
