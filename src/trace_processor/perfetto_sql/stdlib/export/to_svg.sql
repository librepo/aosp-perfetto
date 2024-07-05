--
-- Copyright 2024 The Android Open Source Project
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     https://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

include perfetto module slices.hierarchy;

create or replace perfetto function _svg_builder(
  ts LONG,
  dur LONG,
  name STRING,
  depth LONG,
  xRes LONG,
  yRes LONG
)
returns STRING AS
select
  '<g style="transform: '
  || 'translate(' || cast(round($ts / $xRes) as int) || 'px, '
  || ($depth * $yRes) || 'px)"> '
  || '<rect '
  || ' width="' || cast(round($dur / $xRes) as int) || '"'
  || ' height="' || $yRes || '"'
  || ' fill="hsl('
  || cast(abs(hash($name)) % 360 as string)
  || ', 45%, '
  || cast(((abs(hash($name)) % 40) + 40) as string)
  || '%)" />'
  || '<foreignObject width="' || cast(round($dur / $xRes) as int) '"'
  || ' height="' || $yRes
  || '">'
  || $name
  || "</foreignObject>"
  || '</g>';

create or replace perfetto macro _svg_from_slices_in_interval(
  slice_table TableOrSubquery,
  xRes Expr,
  yRes Expr
)
returns Expr AS (
  with
    tsMin as (
      select m.ts as ts
      from $slice_table m
      order by m.ts
      limit 1
    ),
    tsMax as (
      select m.ts + m.dur as ts
      from $slice_table m
      order by m.ts desc
      limit 1
    ),
    depthMax as (
      select m.depth
      from $slice_table m
      order by m.depth desc
      limit 1
    )
  select
    '<svg xmlns="http://www.w3.org/2000/svg" xmlns:svg="http://www.w3.org/2000/svg" viewBox="0 0 '
    || cast(((select ts from tsMax) - (select ts from tsMin)) / $xRes as string)
    || ' '
    || cast(((select depth + 1 from depthMax) * $yRes) as string)
    || '">'
    || group_concat(
        _svg_builder(
          s.ts - (select ts from tsMin),
          s.dur,
          s.name,
          s.depth,
          $xRes,
          $yRes
        ),
        ''
      )
    || '</svg>'
  from $slice_table s
  where cast((s.dur / $xRes) as int) > 0
);

-- select _svg_from_slices_in_interval!(
--   (
--     select ts, dur, depth, s.name
--     from slice s
--     join thread_track on s.track_id = thread_track.id
--     join thread using (utid)
--     where tid = 20035
--       and s.ts >= 261195320937396
--       and s.ts <= 261195320937396 + 93038395
--   ),
--   50000,
--   20
-- ) as s;
