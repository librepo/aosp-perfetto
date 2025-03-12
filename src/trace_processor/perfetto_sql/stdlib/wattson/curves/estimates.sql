INCLUDE PERFETTO MODULE wattson.cpu_split;

INCLUDE PERFETTO MODULE wattson.curves.utils;

INCLUDE PERFETTO MODULE wattson.curves.w_cpu_dependence;

INCLUDE PERFETTO MODULE wattson.curves.w_dsu_dependence;

INCLUDE PERFETTO MODULE wattson.device_infos;

CREATE PERFETTO VIEW _curves_w_dependencies (
  ts TIMESTAMP,
  dur DURATION,
  freq_0 LONG,
  idle_0 LONG,
  freq_1 LONG,
  idle_1 LONG,
  freq_2 LONG,
  idle_2 LONG,
  freq_3 LONG,
  idle_3 LONG,
  cpu0_curve DOUBLE,
  cpu1_curve DOUBLE,
  cpu2_curve DOUBLE,
  cpu3_curve DOUBLE,
  cpu4_curve DOUBLE,
  cpu5_curve DOUBLE,
  cpu6_curve DOUBLE,
  cpu7_curve DOUBLE,
  l3_hit_count LONG,
  l3_miss_count LONG,
  suspended BOOL,
  no_static LONG,
  all_cpu_deep_idle LONG,
  dependent_freq LONG,
  dependent_policy LONG
) AS
-- Table that is dependent on differet CPU's frequency
SELECT
  *
FROM _w_cpu_dependence
UNION ALL
-- Table that is dependent of devfreq frequency
SELECT
  *
FROM _w_dsu_dependence;

CREATE PERFETTO TABLE _system_state_curves AS
SELECT
  base.ts,
  base.dur,
  -- base.cpu[0-3]_curve will be non-zero if CPU has 1D dependency
  -- base.cpu[0-3]_curve will be zero if device is suspended or deep idle
  -- base.cpu[0-3]_curve will be NULL if 2D dependency required
  iif(suspended, 0.0, coalesce(base.cpu0_curve, lut0.curve_value)) AS cpu0_curve,
  iif(suspended, 0.0, coalesce(base.cpu1_curve, lut1.curve_value)) AS cpu1_curve,
  iif(suspended, 0.0, coalesce(base.cpu2_curve, lut2.curve_value)) AS cpu2_curve,
  iif(suspended, 0.0, coalesce(base.cpu3_curve, lut3.curve_value)) AS cpu3_curve,
  -- base.cpu[4-7]_curve will be non-zero if CPU has 1D dependency
  -- base.cpu[4-7]_curve will be zero if device is suspended or deep idle
  -- base.cpu[4-7]_curve will be NULL if CPU doesn't exist on device
  iif(suspended, 0.0, coalesce(base.cpu4_curve, 0.0)) AS cpu4_curve,
  iif(suspended, 0.0, coalesce(base.cpu5_curve, 0.0)) AS cpu5_curve,
  iif(suspended, 0.0, coalesce(base.cpu6_curve, 0.0)) AS cpu6_curve,
  iif(suspended, 0.0, coalesce(base.cpu7_curve, 0.0)) AS cpu7_curve,
  iif(no_static = 1, 0.0, coalesce(static_1d.curve_value, static_2d.curve_value)) AS static_curve,
  iif(all_cpu_deep_idle = 1, 0, base.l3_hit_count * l3_hit_lut.curve_value) AS l3_hit_value,
  iif(all_cpu_deep_idle = 1, 0, base.l3_miss_count * l3_miss_lut.curve_value) AS l3_miss_value
FROM _curves_w_dependencies AS base
-- LUT for 2D dependencies
LEFT JOIN _filtered_curves_2d AS lut0
  ON lut0.freq_khz = base.freq_0
  AND lut0.other_policy = base.dependent_policy
  AND lut0.other_freq_khz = base.dependent_freq
  AND lut0.idle = base.idle_0
LEFT JOIN _filtered_curves_2d AS lut1
  ON lut1.freq_khz = base.freq_1
  AND lut1.other_policy = base.dependent_policy
  AND lut1.other_freq_khz = base.dependent_freq
  AND lut1.idle = base.idle_1
LEFT JOIN _filtered_curves_2d AS lut2
  ON lut2.freq_khz = base.freq_2
  AND lut2.other_policy = base.dependent_policy
  AND lut2.other_freq_khz = base.dependent_freq
  AND lut2.idle = base.idle_2
LEFT JOIN _filtered_curves_2d AS lut3
  ON lut3.freq_khz = base.freq_3
  AND lut3.other_policy = base.dependent_policy
  AND lut3.other_freq_khz = base.dependent_freq
  AND lut3.idle = base.idle_3
-- LUT for static curve lookup
LEFT JOIN _filtered_curves_2d AS static_2d
  ON static_2d.freq_khz = base.freq_0
  AND static_2d.other_policy = base.dependent_policy
  AND static_2d.other_freq_khz = base.dependent_freq
  AND static_2d.idle = 255
LEFT JOIN _filtered_curves_1d AS static_1d
  ON static_1d.policy = 0 AND static_1d.freq_khz = base.freq_0 AND static_1d.idle = 255
-- LUT joins for L3 cache
LEFT JOIN _filtered_curves_l3 AS l3_hit_lut
  ON l3_hit_lut.freq_khz = base.freq_0
  AND l3_hit_lut.other_policy = base.dependent_policy
  AND l3_hit_lut.other_freq_khz = base.dependent_freq
  AND l3_hit_lut.action = 'hit'
LEFT JOIN _filtered_curves_l3 AS l3_miss_lut
  ON l3_miss_lut.freq_khz = base.freq_0
  AND l3_miss_lut.other_policy = base.dependent_policy
  AND l3_miss_lut.other_freq_khz = base.dependent_freq
  AND l3_miss_lut.action = 'miss';

CREATE PERFETTO TABLE _system_state_mw AS
SELECT
  ts,
  dur,
  cpu0_curve AS cpu0_mw,
  cpu1_curve AS cpu1_mw,
  cpu2_curve AS cpu2_mw,
  cpu3_curve AS cpu3_mw,
  cpu4_curve AS cpu4_mw,
  cpu5_curve AS cpu5_mw,
  cpu6_curve AS cpu6_mw,
  cpu7_curve AS cpu7_mw,
  -- LUT for l3 is scaled by 10^6 to save resolution and in units of kWs. Scale
  -- this by 10^3 so when divided by ns, result is in units of mW
  (
    (
      coalesce(l3_hit_value, 0) + coalesce(l3_miss_value, 0)
    ) * 1000 / dur
  ) + static_curve AS dsu_scu_mw
FROM _system_state_curves;

CREATE PERFETTO FUNCTION _windowed_system_state_mw(
    ts TIMESTAMP,
    dur LONG
)
RETURNS TABLE (
  cpu0_mw DOUBLE,
  cpu1_mw DOUBLE,
  cpu2_mw DOUBLE,
  cpu3_mw DOUBLE,
  cpu4_mw DOUBLE,
  cpu5_mw DOUBLE,
  cpu6_mw DOUBLE,
  cpu7_mw DOUBLE,
  dsu_scu_mw DOUBLE
) AS
SELECT
  sum(ss.cpu0_mw * ss.dur) / sum(ss.dur) AS cpu0_mw,
  sum(ss.cpu1_mw * ss.dur) / sum(ss.dur) AS cpu1_mw,
  sum(ss.cpu2_mw * ss.dur) / sum(ss.dur) AS cpu2_mw,
  sum(ss.cpu3_mw * ss.dur) / sum(ss.dur) AS cpu3_mw,
  sum(ss.cpu4_mw * ss.dur) / sum(ss.dur) AS cpu4_mw,
  sum(ss.cpu5_mw * ss.dur) / sum(ss.dur) AS cpu5_mw,
  sum(ss.cpu6_mw * ss.dur) / sum(ss.dur) AS cpu6_mw,
  sum(ss.cpu7_mw * ss.dur) / sum(ss.dur) AS cpu7_mw,
  sum(ss.dsu_scu_mw * ss.dur) / sum(ss.dur) AS dsu_scu_mw
FROM _interval_intersect_single!($ts, $dur, _ii_subquery!(_system_state_mw)) AS ii
JOIN _system_state_mw AS ss
  ON ss._auto_id = id;
