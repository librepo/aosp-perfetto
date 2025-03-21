#!/usr/bin/env python3
# Copyright (C) 2024 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License a
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from python.generators.diff_tests.testing import Csv, TextProto
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import TestSuite


class FtraceCrop(TestSuite):

  # Expect the first begin event on cpu1 gets suppressed as it is below the
  # maximum of previous_bundle_end_timestamps.
  def test_crop_atrace_slice(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        packet { ftrace_events {
          cpu: 1
          previous_bundle_end_timestamp: 1000
          event {
            timestamp: 1500
            pid: 42
            print { buf: "B|42|FilteredOut\n" }
          }
          event {
            timestamp: 2700
            pid: 42
            print { buf: "E|42\n" }
          }
        }}
        packet { ftrace_events {
          cpu: 0
          previous_bundle_end_timestamp: 2000
          event {
            timestamp: 2200
            pid: 42
            print { buf: "B|42|Kept\n" }
          }
        }}
        """),
        query="""
        select
          ts,
          rtrim(extract_arg(raw.arg_set_id, "buf"), char(0x0a)) as raw_print,
          slice.dur as slice_dur,
          slice.name as slice_name
        from raw left join slice using (ts)
        """,
        out=Csv("""
        "ts","raw_print","slice_dur","slice_name"
        1500,"B|42|FilteredOut","[NULL]","[NULL]"
        2200,"B|42|Kept",500,"Kept"
        2700,"E|42","[NULL]","[NULL]"
        """))

  # As test_crop_atrace_slice, with the older "last_read_event_timestamp" field
  def test_crop_atrace_slice_legacy_field(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        packet { ftrace_events {
          cpu: 1
          last_read_event_timestamp: 1000
          event {
            timestamp: 1500
            pid: 42
            print { buf: "B|42|FilteredOut\n" }
          }
          event {
            timestamp: 2700
            pid: 42
            print { buf: "E|42\n" }
          }
        }}
        packet { ftrace_events {
          cpu: 0
          last_read_event_timestamp: 2000
          event {
            timestamp: 2200
            pid: 42
            print { buf: "B|42|Kept\n" }
          }
        }}
        """),
        query="""
        select
          ts,
          rtrim(extract_arg(raw.arg_set_id, "buf"), char(0x0a)) as raw_print,
          slice.dur as slice_dur,
          slice.name as slice_name
        from raw left join slice using (ts)
        """,
        out=Csv("""
        "ts","raw_print","slice_dur","slice_name"
        1500,"B|42|FilteredOut","[NULL]","[NULL]"
        2200,"B|42|Kept",500,"Kept"
        2700,"E|42","[NULL]","[NULL]"
        """))

  # First compact_switch per cpu doesn't generate any events, successive
  # switches generate a |raw| entry, but no scheduling slices until past all
  # previous_bundle_end_timestamps.
  def test_crop_compact_sched_switch(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        packet {
          ftrace_events {
            previous_bundle_end_timestamp: 1000
            cpu: 3
            compact_sched {
              intern_table: "zero:3"
              intern_table: "one:3"
              switch_timestamp: 1100
              switch_timestamp: 100
              switch_next_pid: 50
              switch_next_pid: 51
              switch_prev_state: 0
              switch_prev_state: 0
              switch_next_prio: 120
              switch_next_prio: 120
              switch_next_comm_index: 0
              switch_next_comm_index: 1
            }
          }
        }
        packet {
          ftrace_events {
            previous_bundle_end_timestamp: 0
            cpu: 6
            compact_sched {
              intern_table: "zero:6"
              intern_table: "one:6"
              intern_table: "two:6"
              intern_table: "three:6"
              switch_timestamp: 500
              switch_timestamp: 100
              switch_timestamp: 500
              switch_timestamp: 100
              switch_next_pid: 40
              switch_next_pid: 41
              switch_next_pid: 42
              switch_next_pid: 43
              switch_prev_state: 0
              switch_prev_state: 0
              switch_prev_state: 0
              switch_prev_state: 0
              switch_next_prio: 120
              switch_next_prio: 120
              switch_next_prio: 120
              switch_next_prio: 120
              switch_next_comm_index: 0
              switch_next_comm_index: 1
              switch_next_comm_index: 2
              switch_next_comm_index: 3
            }
          }
        }
        """),
        query="""
        select cpu, ts, dur, tid, thread.name
        from sched join thread using (utid)
        order by cpu asc, ts asc
        """,
        out=Csv("""
        "cpu","ts","dur","tid","name"
        3,1200,-1,51,"one:3"
        6,1100,100,42,"two:6"
        6,1200,-1,43,"three:6"
        """))

  # Test ftrace events crops when primary trace clock is CLOCK_MONOTONIC.
  # tracing_started_ns (in CLOCK_BOOTTIME) needs to be converted to crop
  # correctly.
  def test_crop_monotonic_primary_trace_clock(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        # Primary trace clock is MONOTONIC and MONOTONIC is 4000 ns behind
        # BOOTTIME.
        packet {
          clock_snapshot {
            primary_trace_clock: BUILTIN_CLOCK_MONOTONIC
            clocks {
              clock_id: 6
              timestamp: 5000
            }
            clocks {
              clock_id: 3
              timestamp: 1000
            }
          }
        }
        # Tracing is started at BOOTTIME = 6000.
        packet {
          timestamp: 6000
          trusted_packet_sequence_id: 1
          service_event {
            tracing_started: true
          }
        }
        # Ftrace uses BOOTTIME, but will be converted to MONOTONIC with delta ==
        # -4000.
        packet {
          ftrace_events {
            cpu: 1
            previous_bundle_end_timestamp: 0
            event {
              timestamp: 7000
              pid: 0
              sched_wakeup {
                comm: "StackSamplingPr"
                pid: 58040
                prio: 120
                target_cpu: 1
              }
            }
            event {
              timestamp: 8000
              pid: 0
              cpu_idle {
                state: 0
                cpu_id: 1
              }
            }
            event {
              timestamp: 9000
              pid: 0
              sched_wakeup {
                comm: "StackSamplingPr"
                pid: 58040
                prio: 120
                target_cpu: 1
              }
            }
          }
        }
        """),
        query="""
        select ts, name, ucpu
        from ftrace_event
        """,
        # Timestamp of the events will be 3000, 4000, 5000 and should not be
        # cropped by tracing_started time (BOOTTIME: 6000, MONOTONIC: 2000).
        out=Csv("""
        "ts","name","ucpu"
        3000,"sched_wakeup",1
        4000,"cpu_idle",1
        5000,"sched_wakeup",1
        """))

  # Test ftrace events crops when primary trace clock is CLOCK_MONOTONIC.
  # Clock conversion needs to happen on the host clock domain.
  def test_crop_monotonic_primary_trace_clock_machine_id(self):
    return DiffTestBlueprint(
        trace=TextProto(r"""
        packet {
          # Calculated clock offsets: BOOTTIME: 0, MONOTONIC: -500 (remote
          # MONOTONIC is 500 smaller).
          machine_id: 1001
          remote_clock_sync {
            synced_clocks {
              client_clocks {
                clocks {
                  clock_id: 6
                  timestamp: 5000
                }
                clocks {
                  clock_id: 3
                  timestamp: 1500
                }
              }
              host_clocks {
                clocks {
                  clock_id: 6
                  timestamp: 5100
                }
                clocks {
                  clock_id: 3
                  timestamp: 1100
                }
              }
            }
            synced_clocks {
              client_clocks {
                clocks {
                  clock_id: 6
                  timestamp: 5200
                }
                clocks {
                  clock_id: 3
                  timestamp: 1700
                }
              }
              host_clocks {
                clocks {
                  clock_id: 6
                  timestamp: 5300
                }
                clocks {
                  clock_id: 3
                  timestamp: 1300
                }
              }
            }
          }
        }
        # Primary trace clock is MONOTONIC and MONOTONIC is 4000 ns behind
        # BOOTTIME.
        packet {
          clock_snapshot {
            primary_trace_clock: BUILTIN_CLOCK_MONOTONIC
            clocks {
              clock_id: 6
              timestamp: 5000
            }
            clocks {
              clock_id: 3
              timestamp: 1000
            }
          }
        }
        # Tracing is started at BOOTTIME = 6000, MONOTONIC = 2000.
        packet {
          timestamp: 6000
          trusted_packet_sequence_id: 1
          service_event {
            tracing_started: true
          }
        }
        # Ftrace uses BOOTTIME, but will be converted to MONOTONIC with delta ==
        # -3500 (on the client) and then delta == -500 to the host.
        packet {
          ftrace_events {
            cpu: 1
            previous_bundle_end_timestamp: 0
            event {
              # Remote BOOTIME 7000 will be converted to remote MONOTONIC
              # (-3500) and then to host MONOTONIC (-500).
              timestamp: 7000
              pid: 0
              sched_wakeup {
                comm: "StackSamplingPr"
                pid: 58040
                prio: 120
                target_cpu: 1
              }
            }
            event {
              timestamp: 8000
              pid: 0
              cpu_idle {
                state: 0
                cpu_id: 1
              }
            }
            event {
              timestamp: 9000
              pid: 0
              sched_wakeup {
                comm: "StackSamplingPr"
                pid: 58040
                prio: 120
                target_cpu: 1
              }
            }
          }
          machine_id: 1001
        }
        """),
        query="""
        select ts, name, ucpu
        from ftrace_event
        """,
        # Timestamp of the events will be 3000, 4000, 5000 and should not be
        # cropped by tracing_started time (BOOTTIME: 6000, MONOTONIC: 2000).
        out=Csv("""
        "ts","name","ucpu"
        3000,"sched_wakeup",4097
        4000,"cpu_idle",4097
        5000,"sched_wakeup",4097
        """))
