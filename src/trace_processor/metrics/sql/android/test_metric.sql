CREATE VIEW test_metric_output
AS
SELECT
  TestMetric(
    'metric',
    (
      SELECT
        RepeatedField(
          Metric(
            'name', name))
      FROM process_track
    ));
