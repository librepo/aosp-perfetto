#!/bin/bash
# Copyright (C) 2019 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

set -e

ARTIFACTS=out/android_release_arm64
# ARTIFACTS=out/android_debug_arm64

REPORT_DIR=out/perf
SIMPLEPERF=/Applications/simpleperf
NDK=$(pwd)/buildtools/ndk
TRACE_PROC=$(pwd)/out/mac_release/trace_processor_shell

# PERF_COUNTER="L1-dcache-load-misses"
# PERF_COUNTER="branch-misses"
# PERF_COUNTER="minor-faults"
# PERF_COUNTER="cpu-clock"
# PERF_COUNTER="raw-l2-dcache"
# PERF_COUNTER="instructions"

PAGE_SIZE_KB=4
DRAIN_MS=250
TRACE_TIME_MS=10000
PERF_COUNTER="cpu-clock"
while getopts "hp:d:t:c:" arg; do
  case $arg in
    h)
      echo "usage: [-p page_size_kb] [-d drain_time_ms] [-t trace_time_s] [-c perf_counter]"
      exit 0
      ;;
    d)
      DRAIN_MS=$OPTARG
      ;;
    p)
      PAGE_SIZE_KB=$OPTARG
      ;;
    t)
      TRACE_TIME_MS=$(($OPTARG * 1000))
      ;;
    c)
      PERF_COUNTER=$OPTARG
      ;;
  esac
done

set -x

ninja -C $ARTIFACTS traced traced_probes perfetto busy_threads

adb root &> /dev/null
adb push --sync $ARTIFACTS/traced /data/local/tmp/         > /dev/null
adb push --sync $ARTIFACTS/traced_probes /data/local/tmp/  > /dev/null
adb push --sync $ARTIFACTS/busy_threads /data/local/tmp/   > /dev/null
adb push --sync $ARTIFACTS/perfetto /data/local/tmp/       > /dev/null

adb shell <<EOF
export PERFETTO_CONSUMER_SOCK_NAME=@xx1
export PERFETTO_PRODUCER_SOCK_NAME=@xx2
# export FTRACE_PIPE_OVERRIDE=/data/local/tmp/piperaw

cd /data/local/tmp
setenforce 0
setprop security.perf_harden 0
echo 10000 > /proc/sys/kernel/perf_event_max_sample_rate
stop traced; stop traced_probes;
killall -9 traced 2>/dev/null
killall -9 traced_probes 2>/dev/null
killall -9 busy_threads 2>/dev/null
echo 0 > /d/tracing/tracing_on
rm -f traced_probes.data trace trace.gz
logcat -c

# This generates 4 * 4K = 16K sched slices per second.
./busy_threads --threads=4 --period_us=250 --duty_cycle=2 &
nice -n-5 ./traced &
nice -n-5 ./traced_probes &
sleep 0.5
TP_PID=\$(pidof traced_probes)
# simpleperf record -o traced_probes.data -m 1024 --call-graph fp -f 5000 -e $PERF_COUNTER -p \$TP_PID &
sleep 0.5
echo 'buffers { size_kb: 262144 }; buffers { size_kb: 16384 };
    data_sources { config { name: "linux.ftrace";
      ftrace_config { buffer_size_kb: 16384; drain_period_ms: $DRAIN_MS;
        ftrace_events: "sched/sched_switch";
        ftrace_events: "power/cpu_frequency";
        ftrace_events: "power/cpu_idle";
     } } };
     data_sources { config { name: "linux.process_stats"; target_buffer: 1 } }
     data_sources { config { name: "perfetto.metatrace"; target_buffer: 1 } }
     producers { producer_name: "perfetto.traced_probes";  shm_size_kb: 1024; page_size_kb: $PAGE_SIZE_KB; }
     duration_ms: $TRACE_TIME_MS' | ./perfetto -o trace --txt -c -
killall -KILL busy_threads
killall -TERM traced_probes
while pidof simpleperf; do sleep 0.1; done > /dev/null
killall -KILL traced
EOF

mkdir -p $REPORT_DIR
cd $REPORT_DIR
BUILD_ID=$(adb shell getprop ro.build.id)
PRODUCT=$(adb shell getprop ro.build.product)
TS=$(date '+%H_%M_%S')
FNAME="${TS}-${PRODUCT}-${BUILD_ID}-D${DRAIN_MS}ms-P${PAGE_SIZE_KB}K-T${TRACE_TIME_MS}ms-${PERF_COUNTER}"

adb pull /data/local/tmp/trace $FNAME.trace

set +e

if adb shell test -f /data/local/tmp/traced_probes.data; then
  adb pull /data/local/tmp/traced_probes.data $FNAME.perf-data
  # $SIMPLEPERF/binary_cache_builder.py -i $FNAME.perf-data --ndk_path=$NDK
  $SIMPLEPERF/pprof_proto_generator.py -i $FNAME.perf-data -o $FNAME.pprof
  $SIMPLEPERF/report_html.py -i $FNAME.perf-data -o $FNAME.html --no_browser
fi

# select count(*) from sched left join thread using(utid) where thread.name like 'busy_thread%'
cat > /tmp/query <<EOF
select sum(dur)/1e9 as t, sum(dur)*100.0/(select end_ts - start_ts from trace_bounds) as usg from sched left join thread using(utid) where thread.name like 'traced_probes%'
EOF

$TRACE_PROC -q /tmp/query $FNAME.trace