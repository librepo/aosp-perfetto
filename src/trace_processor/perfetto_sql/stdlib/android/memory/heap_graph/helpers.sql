INCLUDE PERFETTO MODULE graphs.scan;

CREATE PERFETTO MACRO _heap_graph_type_path_hash(
    tab TableOrSubquery
)
RETURNS TableOrSubquery AS
(
  SELECT
    id,
    path_hash,
    parent_path_hash
  FROM _graph_scan!(
    (
      SELECT parent_id AS source_node_id, id AS dest_node_id
      FROM $tab
      WHERE parent_id IS NOT NULL
    ),
    (
      SELECT
        t.id,
        o.type_id as parent_type_id,
        HASH(
          o.upid,
          o.graph_sample_ts,
          o.type_id,
          IFNULL(o.root_type, ''),
          IFNULL(o.heap_type, '')
        ) AS path_hash,
        0 AS parent_path_hash
      FROM $tab t
      JOIN heap_graph_object o USING (id)
      WHERE t.parent_id IS NULL
    ),
    (parent_type_id, path_hash, parent_path_hash),
    (
      SELECT
        t.id,
        o.type_id as parent_type_id,
        IIF(
          o.type_id = t.parent_type_id,
          t.path_hash,
          HASH(t.path_hash, o.type_id, IFNULL(o.heap_type, ""))
        ) AS path_hash,
        IIF(
          o.type_id = t.parent_type_id,
          t.parent_path_hash,
          t.path_hash
        ) AS parent_path_hash
      FROM $table t
      JOIN heap_graph_object o USING (id)
    )
  )
  ORDER BY
    id
);

CREATE PERFETTO MACRO _heap_graph_path_hash_aggregate(
    tab TableOrSubquery
)
RETURNS TableOrSubquery AS
(
  WITH
    x AS (
      SELECT
        o.graph_sample_ts,
        o.upid,
        path_hash,
        parent_path_hash,
        coalesce(c.deobfuscated_name, c.name) AS name,
        o.root_type,
        o.heap_type,
        count() AS self_count,
        sum(o.self_size) AS self_size,
        sum(o.native_size > 0) AS self_native_count,
        sum(o.native_size) AS self_native_size
      FROM $tab
      JOIN heap_graph_object AS o
        USING (id)
      JOIN heap_graph_class AS c
        ON o.type_id = c.id
      GROUP BY
        path_hash
    )
  SELECT
    graph_sample_ts,
    upid,
    hash(path_hash, 'native', '') AS path_hash,
    path_hash AS parent_path_hash,
    '[native] ' || x.name AS name,
    root_type,
    'native' AS heap_type,
    sum(x.self_native_count) AS self_count,
    sum(x.self_native_size) AS self_size
  FROM x
  WHERE
    x.self_native_size > 0
  GROUP BY
    path_hash
  UNION ALL
  SELECT
    graph_sample_ts,
    upid,
    path_hash,
    parent_path_hash,
    name,
    root_type,
    heap_type,
    self_count,
    self_size
  FROM x
  ORDER BY
    path_hash
);

CREATE PERFETTO MACRO _heap_graph_path_hashes_to_class_tree(
    tab TableOrSubquery
)
RETURNS TableOrSubquery AS
(
  SELECT
    graph_sample_ts,
    upid,
    _auto_id AS id,
    (
      SELECT
        p._auto_id
      FROM $tab AS p
      WHERE
        c.parent_path_hash = p.path_hash
    ) AS parent_id,
    name,
    root_type,
    heap_type,
    self_count,
    self_size
  FROM $tab AS c
  ORDER BY
    id
);
