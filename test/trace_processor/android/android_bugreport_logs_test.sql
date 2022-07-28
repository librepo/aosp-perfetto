select datetime(ts/1e9, 'unixepoch') as tm, prio, tag, msg
from android_logs
order by ts desc limit 10;
