INCLUDE PERFETTO MODULE time.conversion;

INCLUDE PERFETTO MODULE android.frames.timeline;

CREATE PERFETTO TABLE _frame_id_count_in_actual_timeline AS
SELECT
  cast_int!(name) AS frame_id,
  min(id) AS id,
  min(ts) AS ts,
  max(dur) AS dur,
  max(ts + dur) AS ts_end,
  count() AS count
FROM actual_frame_timeline_slice
GROUP BY
  1;

CREATE PERFETTO TABLE _frame_id_count_in_expected_timeline AS
SELECT
  cast_int!(name) AS frame_id,
  id,
  count() AS count
FROM expected_frame_timeline_slice
GROUP BY
  1;

CREATE PERFETTO TABLE android_frames_overrun (
  -- Frame id.
  frame_id LONG,
  -- Difference between `expected` and `actual` frame ends. Negative if frame
  -- didn't miss deadline.
  overrun LONG
) AS
SELECT
  frame_id,
  (
    act_slice.ts + act_slice.dur
  ) - (
    exp_slice.ts + exp_slice.dur
  ) AS overrun
FROM _frame_id_count_in_actual_timeline AS act
JOIN _frame_id_count_in_expected_timeline AS exp
  USING (frame_id)
JOIN slice AS act_slice
  ON (
    act.id = act_slice.id
  )
JOIN slice AS exp_slice
  ON (
    exp.id = exp_slice.id
  );

CREATE PERFETTO TABLE android_frames_ui_time (
  -- Frame id
  frame_id LONG,
  -- UI time duration
  ui_time LONG
) AS
SELECT
  frame_id,
  dur AS ui_time
FROM android_frames_choreographer_do_frame AS f
JOIN slice
  USING (id);

CREATE PERFETTO TABLE android_app_vsync_delay_per_frame (
  -- Frame id
  frame_id LONG,
  -- App VSYNC delay.
  app_vsync_delay LONG
) AS
-- As there can be multiple `DrawFrame` slices, the `frames_surface_slices`
-- table contains multiple rows for the same `frame_id` which only differ on
-- `draw_frame_id`. As we don't care about `draw_frame_id` we can just collapse
-- them.
WITH
  distinct_frames AS (
    SELECT
      frame_id,
      do_frame_id,
      actual_frame_timeline_id,
      expected_frame_timeline_id
    FROM android_frames
    GROUP BY
      1
  )
SELECT
  frame_id,
  act.ts - exp.ts AS app_vsync_delay
FROM distinct_frames AS f
JOIN slice AS exp
  ON (
    f.expected_frame_timeline_id = exp.id
  )
JOIN slice AS act
  ON (
    f.actual_frame_timeline_id = act.id
  );

CREATE PERFETTO TABLE android_cpu_time_per_frame (
  -- Frame id
  frame_id LONG,
  -- Difference between actual timeline of the frame and
  -- `Choreographer#doFrame`. See `android_app_vsync_delay_per_frame` table for more details.
  app_vsync_delay LONG,
  -- Duration of `Choreographer#doFrame` slice.
  do_frame_dur DURATION,
  -- Duration of `DrawFrame` slice. Summed duration of all `DrawFrame`
  -- slices, if more than one. See `android_frames_draw_frame` for more details.
  draw_frame_dur DURATION,
  -- CPU time across the UI Thread + RenderThread.
  cpu_time LONG
) AS
WITH
  all_draw_frames AS (
    SELECT
      frame_id,
      sum(dur) AS draw_frame_dur
    FROM android_frames_draw_frame
    JOIN slice
      USING (id)
    GROUP BY
      frame_id
  ),
  distinct_frames AS (
    SELECT
      frame_id,
      do_frame_id,
      actual_frame_timeline_id
    FROM android_frames
    GROUP BY
      1
  )
SELECT
  frame_id,
  app_vsync_delay,
  do_frame.dur AS do_frame_dur,
  draw_frame_dur,
  app_vsync_delay + do_frame.dur + draw_frame_dur AS cpu_time
FROM android_app_vsync_delay_per_frame
JOIN all_draw_frames
  USING (frame_id)
JOIN distinct_frames AS f
  USING (frame_id)
JOIN slice AS do_frame
  ON (
    f.do_frame_id = do_frame.id
  );

CREATE PERFETTO TABLE _cpu_time_per_frame_fallback (
  -- Frame id.
  frame_id LONG,
  -- Estimated cpu time.
  estimated_cpu_time LONG
) AS
SELECT
  frame_id,
  ui_time + time_from_ms(5) AS estimated_cpu_time
FROM android_frames_ui_time;

CREATE PERFETTO TABLE _estimated_cpu_time_per_frame (
  frame_id LONG,
  cpu_time LONG
) AS
SELECT
  frame_id,
  iif(r.cpu_time IS NULL, f.estimated_cpu_time, r.cpu_time) AS cpu_time
FROM _cpu_time_per_frame_fallback AS f
LEFT JOIN android_cpu_time_per_frame AS r
  USING (frame_id);

CREATE PERFETTO TABLE android_frame_stats (
  -- Frame id.
  frame_id LONG,
  -- The amount by which each frame missed of hit its deadline. See
  -- `android_frames_overrun` for details.
  overrun LONG,
  -- How much time did the frame take across the UI Thread + RenderThread.
  cpu_time LONG,
  -- How much time did the frame's Choreographer callbacks take.
  ui_time LONG,
  -- Was frame janky.
  was_jank BOOL,
  -- CPU time of the frame took over 20ms.
  was_slow_frame BOOL,
  -- CPU time of the frame took over 50ms.
  was_big_jank BOOL,
  -- CPU time of the frame took over 200ms.
  was_huge_jank BOOL
) AS
SELECT
  frame_id,
  overrun,
  cpu_time,
  ui_time,
  iif(overrun > 0, 1, NULL) AS was_jank,
  iif(cpu_time > time_from_ms(20), 1, NULL) AS was_slow_frame,
  iif(cpu_time > time_from_ms(50), 1, NULL) AS was_big_jank,
  iif(cpu_time > time_from_ms(200), 1, NULL) AS was_huge_jank
FROM android_frames_overrun
JOIN android_frames_ui_time
  USING (frame_id)
JOIN _estimated_cpu_time_per_frame
  USING (frame_id);
