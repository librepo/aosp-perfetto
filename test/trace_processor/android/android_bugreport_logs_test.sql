with
initial as
  (select
    (select count(*) from android_logs) as cnt,
    ts, prio, tag, msg from android_logs
    order by ts asc
    limit 10
),
latest as
  (select
    (select count(*) from android_logs) as cnt,
    ts, prio, tag, msg from android_logs
    order by ts desc
    limit 10
)
select * from initial union all select * from latest;
