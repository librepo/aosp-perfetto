# Debug Tracks

Debug Tracks are a way to display tabular results from running a PerfettoSQL
query as a new so-called "debug" track. Specifically, if the resultant table is
[`slice`-like](sql-tables.autogen#slice), a debug track can be created from it.

For a result table to be `slice`-like, it should include:

1.  An `id` (a unique identifier for this slice) column.
1.  A `name` (the name of the slice) column.
1.  A `ts` (the timestamp, in nanoseconds, at the start of the slice) column.
1.  (Optionally) a `dur` (the duration, in nanoseconds, of the slice) column.

To create a new debug track:

1.  Run a SQL query, and ensure its results are `slice`-like (as described
    above).
    ![Query for debug track](/docs/images/debug-tracks/debug-tracks-query.png)

1.  Navigate to the Timeline view, and click on "Show debug track" to set up a
    new debug track.
    ![Create a new debug track](/docs/images/debug-tracks/debug-tracks-create.png)

1.  The debug track is visible near the top of the Timeline view with slices
    from the table from which the track was created.
    ![Resultant debug track](/docs/images/debug-tracks/debug-tracks-result.png)
