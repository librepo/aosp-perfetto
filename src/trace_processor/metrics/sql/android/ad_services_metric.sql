CREATE OR REPLACE PERFETTO FUNCTION GET_EVENT_LATENCY_TABLE(event_name STRING)
RETURNS TABLE (latency LONG) AS
SELECT
  dur / 1e6 as latency
FROM
  slices
WHERE
  name = $event_name;

CREATE VIEW ad_services_metric_output AS
SELECT
  AdServicesMetric(
    'ui_metric',
    (
      SELECT
        RepeatedField(
          AdServicesUiMetric('latency', latency)
        )
      FROM
        GET_EVENT_LATENCY_TABLE("NotificationTriggerEvent")
    ),
    'app_set_id_metric',
    (
      SELECT
        RepeatedField(
          AdServicesAppSetIdMetric(
            'latency', latency
          )
        )
      FROM
        GET_EVENT_LATENCY_TABLE("AdIdCacheEvent")
    ),
    'ad_id_metric',
    (
      SELECT
        RepeatedField(
          AdServicesAdIdMetric('latency', latency)
        )
      FROM
        GET_EVENT_LATENCY_TABLE("AppSetIdEvent")
    )
);
