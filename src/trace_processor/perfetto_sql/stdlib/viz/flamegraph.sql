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
INCLUDE PERFETTO MODULE graphs.scan;

CREATE PERFETTO MACRO _viz_flamegraph_hash_coalesce(
    col ColumnName
)
RETURNS Expr AS
coalesce($col, 0);

-- For each frame in |tab|, returns a row containing the result of running
-- all the filtering operations over that frame's name.
CREATE PERFETTO MACRO _viz_flamegraph_prepare_filter(
    tab TableOrSubquery,
    show_stack Expr,
    hide_stack Expr,
    show_from_frame Expr,
    hide_frame Expr,
    pivot Expr,
    impossible_stack_bits Expr,
    grouping _ColumnNameList
)
RETURNS TableOrSubquery AS
(
  SELECT
    *,
    iif($hide_stack, $impossible_stack_bits, $show_stack) AS stackbits,
    $show_from_frame AS showfromframebits,
    $hide_frame = 0 AS showframe,
    $pivot AS ispivot,
    hash(name, __intrinsic_token_apply!(_viz_flamegraph_hash_coalesce, $grouping)) AS groupinghash
  FROM $tab
  ORDER BY
    id
);

-- Walks the forest from root to leaf and performs the following operations:
--  1) removes frames which were filtered out
--  2) make any pivot nodes become the roots
--  3) computes whether the stack as a whole should be retained or not
CREATE PERFETTO MACRO _viz_flamegraph_filter_frames(
    source TableOrSubquery,
    show_from_frame_bits Expr
)
RETURNS TableOrSubquery AS
(
  WITH
    edges AS (
      SELECT
        parentid AS source_node_id,
        id AS dest_node_id
      FROM $source
      WHERE
        parentid IS NOT NULL
    ),
    inits AS (
      SELECT
        id,
        iif(showframe AND showfromframebits = $show_from_frame_bits, id, NULL) AS filteredid,
        NULL AS filteredparentid,
        NULL AS filteredunpivotedparentid,
        iif(showframe, showfromframebits, 0) AS showfromframebits,
        iif(showframe AND showfromframebits = $show_from_frame_bits, stackbits, 0) AS stackbits
      FROM $source
      WHERE
        parentid IS NULL
    )
  SELECT
    g.filteredid AS id,
    g.filteredparentid AS parentid,
    g.filteredunpivotedparentid AS unpivotedparentid,
    g.stackbits,
    sum(t.value) AS value
  FROM _graph_scan!(
    edges,
    inits,
    (
      filteredid,
      filteredparentid,
      filteredunpivotedparentid,
      showfromframebits,
      stackbits
    ),
    (
      SELECT
        t.id,
        iif(
          x.showframe
          AND (
            t.showfromframebits | x.showfromframebits
          ) = $show_from_frame_bits,
          t.id,
          t.filteredid
        ) AS filteredid,
        iif(
          x.showframe
          AND (
            t.showfromframebits | x.showfromframebits
          ) = $show_from_frame_bits,
          iif(x.ispivot, NULL, t.filteredid),
          t.filteredparentid
        ) AS filteredparentid,
        iif(
          x.showframe
          AND (
            t.showfromframebits | x.showfromframebits
          ) = $show_from_frame_bits,
          t.filteredid,
          t.filteredparentid
        ) AS filteredunpivotedparentid,
        iif(x.showframe, (
          t.showfromframebits | x.showfromframebits
        ), t.showfromframebits) AS showfromframebits,
        iif(
          x.showframe
          AND (
            t.showfromframebits | x.showfromframebits
          ) = $show_from_frame_bits,
          (
            t.stackbits | x.stackbits
          ),
          t.stackbits
        ) AS stackbits
      FROM $table AS t
      JOIN $source AS x
        USING (id)
    )
  ) AS g
  JOIN $source AS t
    USING (id)
  WHERE
    filteredid IS NOT NULL
  GROUP BY
    filteredid
  ORDER BY
    filteredid
);

-- Walks the forest from leaves to root and does the following:
--   1) removes nodes whose stacks are filtered out
--   2) computes the cumulative value for each node (i.e. the sum of the self
--      value of the node and all descendants).
CREATE PERFETTO MACRO _viz_flamegraph_accumulate(
    filtered TableOrSubquery,
    showstackbits Expr
)
RETURNS TableOrSubquery AS
(
  WITH
    edges AS (
      SELECT
        id AS source_node_id,
        parentid AS dest_node_id
      FROM $filtered
      WHERE
        parentid IS NOT NULL
    ),
    inits AS (
      SELECT
        f.id,
        f.value AS cumulativevalue
      FROM $filtered AS f
      LEFT JOIN $filtered AS c
        ON c.parentid = f.id
      WHERE
        c.id IS NULL AND f.stackbits = $showstackbits
    )
  SELECT
    id,
    cumulativevalue
  FROM _graph_aggregating_scan!(
    edges,
    inits,
    (
      cumulativevalue
    ),
    (
      SELECT
        x.id,
        x.childvalue + iif(t.stackbits = $showstackbits, t.value, 0) AS cumulativevalue
      FROM (
        SELECT
          id,
          sum(cumulativevalue) AS childvalue
        FROM $table
        GROUP BY
          id
      ) AS x
      JOIN $filtered AS t
        USING (id)
    )
  )
  ORDER BY
    id
);

CREATE PERFETTO MACRO _viz_flamegraph_s_prefix(
    col ColumnName
)
RETURNS Expr AS
s.$col;

-- Propogates the cumulative value of the pivot nodes to the roots
-- and computes the "fingerprint" of the path.
CREATE PERFETTO MACRO _viz_flamegraph_upwards_hash(
    source TableOrSubquery,
    filtered TableOrSubquery,
    accumulated TableOrSubquery,
    grouping _ColumnNameList,
    grouped _ColumnNameList
)
RETURNS TableOrSubquery AS
(
  WITH
    edges AS (
      SELECT
        id AS source_node_id,
        unpivotedparentid AS dest_node_id
      FROM $filtered
      WHERE
        unpivotedparentid IS NOT NULL
    ),
    inits AS (
      SELECT
        f.id,
        hash(-1, s.groupinghash) AS hash,
        NULL AS parenthash,
        -1 AS depth,
        a.cumulativevalue
      FROM $filtered AS f
      JOIN $source AS s
        USING (id)
      JOIN $accumulated AS a
        USING (id)
      WHERE
        s.ispivot AND a.cumulativevalue > 0
    )
  SELECT
    g.id,
    g.hash,
    g.parenthash,
    g.depth,
    s.name,
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouping),
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouped),
    f.value,
    g.cumulativevalue
  FROM _graph_scan!(
    edges,
    inits,
    (hash, parenthash, depth, cumulativevalue),
    (
      SELECT
        t.id,
        hash(t.hash, x.groupinghash) AS hash,
        t.hash AS parenthash,
        t.depth - 1 AS depth,
        t.cumulativevalue
      FROM $table AS t
      JOIN $source AS x
        USING (id)
    )
  ) AS g
  JOIN $source AS s
    USING (id)
  JOIN $filtered AS f
    USING (id)
);

-- Computes the "fingerprint" of the path by walking from the laves
-- to the root.
CREATE PERFETTO MACRO _viz_flamegraph_downwards_hash(
    source TableOrSubquery,
    filtered TableOrSubquery,
    accumulated TableOrSubquery,
    grouping _ColumnNameList,
    grouped _ColumnNameList,
    showdownward Expr
)
RETURNS TableOrSubquery AS
(
  WITH
    edges AS (
      SELECT
        parentid AS source_node_id,
        id AS dest_node_id
      FROM $filtered
      WHERE
        parentid IS NOT NULL
    ),
    inits AS (
      SELECT
        f.id,
        hash(1, s.groupinghash) AS hash,
        NULL AS parenthash,
        1 AS depth
      FROM $filtered AS f
      JOIN $source AS s
        USING (id)
      WHERE
        f.parentid IS NULL AND $showdownward
    )
  SELECT
    g.id,
    g.hash,
    g.parenthash,
    g.depth,
    s.name,
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouping),
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouped),
    f.value,
    a.cumulativevalue
  FROM _graph_scan!(
    edges,
    inits,
    (hash, parenthash, depth),
    (
      SELECT
        t.id,
        hash(t.hash, x.groupinghash) AS hash,
        t.hash AS parenthash,
        t.depth + 1 AS depth
      FROM $table AS t
      JOIN $source AS x
        USING (id)
    )
  ) AS g
  JOIN $source AS s
    USING (id)
  JOIN $filtered AS f
    USING (id)
  JOIN $accumulated AS a
    USING (id)
  ORDER BY
    hash
);

CREATE PERFETTO MACRO _col_list_id(
    a ColumnName
)
RETURNS ColumnName AS
$a;

-- Converts a table of hashes and paretn hashes into ids and parent
-- ids, grouping all hashes together.
CREATE PERFETTO MACRO _viz_flamegraph_merge_hashes(
    hashed TableOrSubquery,
    grouping _ColumnNameList,
    grouped_agged_exprs _ColumnNameList
)
RETURNS TableOrSubquery AS
(
  SELECT
    _auto_id AS id,
    (
      SELECT
        p._auto_id
      FROM $hashed AS p
      WHERE
        p.hash = c.parenthash
      LIMIT 1
    ) AS parentid,
    depth,
    name,
    -- The grouping columns should be passed through as-is because the
    -- hash took them into account: we would not merged any nodes where
    -- the grouping columns were different.
    __intrinsic_token_apply!(_col_list_id, $grouping),
    __intrinsic_token_apply!(_col_list_id, $grouped_agged_exprs),
    sum(value) AS value,
    sum(cumulativevalue) AS cumulativevalue
  FROM $hashed AS c
  GROUP BY
    hash
);

-- Performs a "layout" of nodes in the flamegraph relative to their
-- siblings.
CREATE PERFETTO MACRO _viz_flamegraph_local_layout(
    merged TableOrSubquery
)
RETURNS TableOrSubquery AS
(
  WITH
    partial_layout AS (
      SELECT
        id,
        cumulativevalue,
        sum(cumulativevalue) OVER win AS xend
      FROM $merged
      WHERE
        cumulativevalue > 0
      WINDOW win AS (PARTITION BY parentid, depth ORDER BY cumulativevalue DESC ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW)
    )
  SELECT
    id,
    xend - cumulativevalue AS xstart,
    xend
  FROM partial_layout
  ORDER BY
    id
);

-- Walks the graph from root to leaf, propogating the layout of
-- parents to their children.
CREATE PERFETTO MACRO _viz_flamegraph_global_layout(
    merged TableOrSubquery,
    layout TableOrSubquery,
    grouping _ColumnNameList,
    grouped _ColumnNameList
)
RETURNS TableOrSubquery AS
(
  WITH
    edges AS (
      SELECT
        parentid AS source_node_id,
        id AS dest_node_id
      FROM $merged
      WHERE
        parentid IS NOT NULL
    ),
    inits AS (
      SELECT
        h.id,
        1 AS rootdistance,
        l.xstart,
        l.xend
      FROM $merged AS h
      JOIN $layout AS l
        USING (id)
      WHERE
        h.parentid IS NULL
    )
  SELECT
    s.id,
    coalesce(s.parentid, -1) AS parentid,
    iif(s.name = '', 'unknown', s.name) AS name,
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouping),
    __intrinsic_token_apply!(_viz_flamegraph_s_prefix, $grouped),
    s.value AS selfvalue,
    s.cumulativevalue,
    p.cumulativevalue AS parentcumulativevalue,
    s.depth,
    g.xstart,
    g.xend
  FROM _graph_scan!(
    edges,
    inits,
    (rootdistance, xstart, xend),
    (
      SELECT
        t.id,
        t.rootdistance + 1 AS rootdistance,
        t.xstart + w.xstart AS xstart,
        t.xstart + w.xend AS xend
      FROM $table AS t
      JOIN $layout AS w
        USING (id)
    )
  ) AS g
  JOIN $merged AS s
    USING (id)
  LEFT JOIN $merged AS p
    ON s.parentid = p.id
  ORDER BY
    rootdistance,
    xstart
);
