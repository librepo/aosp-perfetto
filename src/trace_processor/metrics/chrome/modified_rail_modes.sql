SELECT RUN_METRIC('chrome/animation.sql') AS suppress_query_output;
SELECT RUN_METRIC('chrome/rail_modes.sql') AS suppress_query_output;

-- Since the scheduler defaults to animation when none of the other RAIL modes
-- apply, animation overestimates the amount of time that actual animation is
-- occurring.
-- So instead we try to divide up animation in other buckets based on other
-- trace events.
DROP VIEW IF EXISTS rail_mode_animation_slices;
CREATE VIEW rail_mode_animation_slices AS
SELECT * FROM combined_overall_rail_slices WHERE rail_mode = "animation";

-- Left-join rail mode animation slices with not_animating_slices which is
-- based on the gaps between vsync events.
DROP TABLE IF EXISTS temp_rail_mode_join_animation;
CREATE VIRTUAL TABLE temp_rail_mode_join_animation
USING SPAN_LEFT_JOIN(rail_mode_animation_slices, not_animating_slices);

-- When the RAIL mode is animation, but there is no actual animation (according
-- to vsync data), then record the mode as foreground_idle instead.
CREATE VIEW modified_rail_slices AS
SELECT ts,
  dur,
  IIF(
    present IS NULL,
    "animation",
    "foreground_idle"
  ) AS mode
FROM temp_rail_mode_join_animation
UNION
SELECT ts,
  dur,
  rail_mode AS mode
FROM combined_overall_rail_slices
WHERE rail_mode <> "animation";