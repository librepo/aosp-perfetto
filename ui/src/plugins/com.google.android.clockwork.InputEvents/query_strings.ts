const INPUT_READ_TIME: string = `
  CREATE TABLE _input_read_time
  AS
  SELECT
  name,
  STR_SPLIT(STR_SPLIT(name, '=', 1), ')', 0) AS inputEventId,
  ts as readTime
  FROM slice
  WHERE name LIKE "%UnwantedInteractionBlocker::notifyMotion%";
`;

const INPUT_DELIVERY_TIME_ACTION_CHANNEL: string = `
  CREATE TABLE _input_delivery_time_action_channel
  AS
  SELECT
    STR_SPLIT(STR_SPLIT(eDEASDCLSlice.name, '=', 2), ')', 0) AS inputEventId,
    STR_SPLIT(STR_SPLIT(pMESlice.name, '=', 2), ')', 0) AS inputAction,
    STR_SPLIT(STR_SPLIT(pMESlice.name, '=', 1), ',', 0) AS inputChannel,
    STR_SPLIT(STR_SPLIT(sMSlice.name, '=', 2), ',', 0) AS inputSeq,
    STR_SPLIT(STR_SPLIT(sMSlice.name, '=', 3), ')', 0) AS inputType,
    dMLSlice.ts as deliveryTime
  FROM slice sMSlice
  JOIN slice pMESlice
    ON sMSlice.parent_id = pMESlice.id
  JOIN slice sDCLSlice
    ON pMESlice.parent_id = sDCLSlice.id
  JOIN slice eDEASDCLSlice 
    ON sDCLSlice.parent_id = eDEASDCLSlice.id
  JOIN slice pDCLSlice 
    ON eDEASDCLSlice.parent_id = pDCLSlice.id
  JOIN slice dELSlice 
    ON pDCLSlice.parent_id = dELSlice.id
  JOIN slice dMLSlice 
    ON dELSlice.parent_id = dMLSlice.id
  WHERE pMESlice.name LIKE "publishMotionEvent%"
  AND inputType LIKE "MOTION" OR inputType LIKE "0x1"; -- is this filter necessary (e.g. crown press)
`;

const INPUT_CONSUME_TIME: string = `
  CREATE TABLE _input_consume_time
  AS
  SELECT
    STR_SPLIT(dIESliceId.name, '=', 3) AS inputEventId,
    dIESlice.ts as consumeTime,
    dIESlice.ts + dIESlice.dur as finishTime,
    process.name as processName
  FROM slice dIESliceId
  JOIN slice dIESlice
    ON dIESliceId.parent_id = dIESlice.id
  JOIN thread_track
    ON dIESliceId.track_id = thread_track.id
  JOIN thread
    USING(utid)
  JOIN process
    USING(upid)
  WHERE dIESliceId.name like "%deliverInputEvent src=%";
`;

const INPUT_FRAMES: string = `
  CREATE TABLE _input_frames
  AS
  SELECT
    CAST(STR_SPLIT(choreographerSlice.name, ' ', 1) AS INTEGER) AS inputSurfaceFrameToken,
    choreographerSlice.ts as startOfFrameNs,
    process.name as processName
  FROM slice choreographerSlice
  JOIN thread_track
    ON choreographerSlice.track_id = thread_track.id
  JOIN thread
    USING(utid)
  JOIN process
    USING(upid)
  WHERE choreographerSlice.name like "Choreographer#doFrame%" and depth = 0;
`;

const FRAME_TIMELINES: string = `
  CREATE TABLE _frame_timelines
  AS
  SELECT
    sfFrame.surface_frame_token as surfaceFrameToken,
    sfFrame.ts + sfFrame.dur as gpuCompletionTs,
    dispFrame.ts + dispFrame.dur as presentTs
  FROM actual_frame_timeline_slice sfFrame
  JOIN actual_frame_timeline_slice dispFrame
    ON sfFrame.display_frame_token = dispFrame.display_frame_token
    AND  sfFrame.id != dispFrame.id
  WHERE dispFrame.surface_frame_token = 0
  AND sfFrame.present_type != "Dropped Frame";
`;

const FIRST_FRAME_AFTER_INPUT: string = `
  CREATE TABLE _first_frame_after_input
  AS
  SELECT
    gpuCompletionTs,
    presentTs,
    processName,
    inputEventId,
    consumeTime,
    finishTime
  FROM (
    SELECT
      ROW_NUMBER() OVER (PARTITION BY inputEventId ORDER BY startOfFrameNs) as rowNum,
      *
    FROM (
      SELECT
        _input_frames.inputSurfaceFrameToken as surfaceFrameToken,
        _input_frames.startOfFrameNs as startOfFrameNs,
        _input_frames.processName as processName,
        _input_consume_time.inputEventId as inputEventId,
        _input_consume_time.consumeTime as consumeTime,
        _input_consume_time.finishTime as finishTime,
        _frame_timelines.gpuCompletionTs as gpuCompletionTs,
        _frame_timelines.presentTs as presentTs      
      FROM _input_frames
      JOIN _input_consume_time
        ON _input_frames.processName = _input_consume_time.processName
        AND _input_frames.startOfFrameNs < _input_consume_time.finishTime + 500000000
        AND _input_frames.startOfFrameNs > _input_consume_time.finishTime
      JOIN _frame_timelines
        ON _frame_timelines.surfaceFrameToken = _input_frames.inputSurfaceFrameToken 
    )
  )
  --JOIN _frame_timelines
  --  USING(surfaceFrameToken)
  WHERE rowNum = 1;
`;

const INPUT_EVENT_TIMELINES: string = `
  CREATE TABLE input_event_timelines
  AS
  SELECT
    _input_read_time.inputEventId as inputEventId,
    _input_read_time.readTime as readTime,
    _input_delivery_time_action_channel.deliveryTime as deliveryTime,
    _input_delivery_time_action_channel.inputChannel as inputChannel,
    _input_delivery_time_action_channel.inputAction as inputAction,
    _input_delivery_time_action_channel.inputType as inputType,
    _first_frame_after_input.consumeTime as consumeTime,
    _first_frame_after_input.finishTime as finishTime,
    _first_frame_after_input.gpuCompletionTs as gpuFinishTime,
    _first_frame_after_input.presentTs as presentTime,
    _first_frame_after_input.processName as processName
  FROM _input_read_time
  JOIN _input_delivery_time_action_channel
    USING(inputEventId)
  JOIN _first_frame_after_input
    ON _input_delivery_time_action_channel.inputChannel LIKE CONCAT('%', _first_frame_after_input.processName, '%')
    AND _input_read_time.inputEventId = _first_frame_after_input.inputEventId;
`;

export const QUERY_STRINGS: string[] = [
  INPUT_READ_TIME,
  INPUT_DELIVERY_TIME_ACTION_CHANNEL,
  INPUT_CONSUME_TIME,
  INPUT_FRAMES,
  FRAME_TIMELINES,
  FIRST_FRAME_AFTER_INPUT,
  INPUT_EVENT_TIMELINES,
];
