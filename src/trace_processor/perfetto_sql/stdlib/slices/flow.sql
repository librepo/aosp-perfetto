INCLUDE PERFETTO MODULE graphs.search;

CREATE PERFETTO INDEX flow_in ON flow(slice_in);

CREATE PERFETTO INDEX flow_out ON flow(slice_out);

CREATE PERFETTO MACRO _slice_following_flow(
    -- A table/view/subquery corresponding to the nodes to start the reachability search.
    -- This table must have a uint32 "id" column.
    source_table TableOrSubquery
)
-- The returned table has the schema (root_node_id, node_id LONG, parent_node_id LONG).
-- |root_node_id| is the id of the starting node under which this edge was encountered.
-- |node_id| is the id of the node from the input graph and |parent_node_id|
-- is the id of the node which was the first encountered predecessor in a DFS
-- search of the graph.
RETURNS TableOrSubquery AS
(
  SELECT
    *
  FROM graph_reachable_weight_bounded_dfs
    !((SELECT slice_out AS source_node_id, slice_in AS dest_node_id, 0 AS edge_weight FROM flow),
      (
        SELECT slice_out AS root_node_id, 1 AS root_target_weight
        FROM flow
        JOIN (SELECT id FROM $source_table) source
          ON slice_out = source.id
      ),
      1)
);
