// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// XXX: clean up
// import {assertExists} from '../base/logging';
import {
  Actions,
  DeferredAction,
} from '../common/actions';
import {Engine, EngineProxy} from '../common/engine';
import {featureFlags, PERF_SAMPLE_FLAG} from '../common/feature_flags';
import {pluginManager} from '../common/plugins';
import {TrackInfo, TrackTags} from '../common/plugin_api';
import {
  NUM,
  NUM_NULL,
  STR,
  STR_NULL,
} from '../common/query_result';
// import {organise} from '../common/track_organiser';
import {SCROLLING_TRACK_GROUP} from '../common/state';
import {ACTUAL_FRAMES_SLICE_TRACK_KIND} from '../tracks/actual_frames';
import {ANDROID_LOGS_TRACK_KIND} from '../tracks/android_log';
import {ASYNC_SLICE_TRACK_KIND} from '../tracks/async_slices';
// import {
//  decideTracks as scrollJankDecideTracks,
// } from '../tracks/chrome_scroll_jank';
import {SLICE_TRACK_KIND} from '../tracks/chrome_slices';
import {COUNTER_TRACK_KIND, CounterScaleOptions} from '../tracks/counter';
import {CPU_FREQ_TRACK_KIND} from '../tracks/cpu_freq';
import {CPU_PROFILE_TRACK_KIND} from '../tracks/cpu_profile';
import {CPU_SLICE_TRACK_KIND} from '../tracks/cpu_slices';
import {
  EXPECTED_FRAMES_SLICE_TRACK_KIND,
} from '../tracks/expected_frames';
import {HEAP_PROFILE_TRACK_KIND} from '../tracks/heap_profile';
import {NULL_TRACK_KIND} from '../tracks/null_track';
import {
  PERF_SAMPLES_PROFILE_TRACK_KIND,
} from '../tracks/perf_samples_profile';
// import {
//  PROCESS_SCHEDULING_TRACK_KIND,
// } from '../tracks/process_scheduling';
// import {PROCESS_SUMMARY_TRACK} from '../tracks/process_summary';
import {THREAD_STATE_TRACK_KIND} from '../tracks/thread_state';
import {sortTracks, Tree, isLeaf} from './track_sorter';
import {v4 as uuidv4} from 'uuid';

const NULL_TRACKS_FLAG = featureFlags.register({
  id: 'nullTracks',
  name: 'Null tracks',
  description: 'Display some empty tracks.',
  defaultValue: false,
});

const TRACKS_V2_FLAG = featureFlags.register({
  id: 'tracksV2',
  name: 'Tracks V2',
  description: 'Show tracks built on top of the Track V2 API.',
  defaultValue: false,
});

// Sets the default 'scale' for counter tracks. If the regex matches
// then the paired mode is used. Entries are in priority order so the
// first match wins.
const COUNTER_REGEX: [RegExp, CounterScaleOptions][] = [
  // Power counters make more sense in rate mode since you're typically
  // interested in the slope of the graph rather than the absolute
  // value.
  [new RegExp('^power\..*$'), 'RATE'],
  // Same for network counters.
  [new RegExp('^.* (Received|Transmitted) KB$'), 'RATE'],
];

function getCounterScale(name: string): CounterScaleOptions|undefined {
  for (const [re, scale] of COUNTER_REGEX) {
    if (name.match(re)) {
      return scale;
    }
  }
  return undefined;
}

async function queryCpus(engine: EngineProxy): Promise<number[]> {
  const cpus = [];
  const queryRes = await engine.query(
       'select distinct(cpu) as cpu from sched order by cpu;');
  for (const it = queryRes.iter({cpu: NUM}); it.valid(); it.next()) {
    cpus.push(it.cpu);
  }
  return cpus;
}

async function queryGpus(engine: EngineProxy): Promise<number> {
  const result = await engine.query(`
    select count(distinct(gpu_id)) as gpuCount
    from gpu_counter_track
    where name = 'gpufreq';
  `);
  return result.firstRow({gpuCount: NUM}).gpuCount;
}

export async function decideTracks(
    engineId: string, engine: Engine): Promise<DeferredAction[]> {
  return (new TrackDecider(engineId, engine)).decideTracks();
}

class TrackDecider {
  private engineId: string;
  private engine: Engine;

  constructor(engineId: string, engine: Engine) {
    this.engineId = engineId;
    this.engine = engine;
  }

  static getTrackName(tags: TrackTags) {
    const {
      name,
      upid,
      utid,
      processName,
      threadName,
      pid,
      tid,
      trackKind,
      threadTrack,
    } = tags;

    const hasName = name !== undefined && name !== null && name !== '[NULL]';
    const hasUpid = upid !== undefined && upid !== null;
    const hasUtid = utid !== undefined && utid !== null;
    const hasProcessName = processName !== undefined && processName !== null;
    const hasThreadName = threadName !== undefined && threadName !== null;
    const hasTid = tid !== undefined && tid !== null;
    const hasPid = pid !== undefined && pid !== null;
    const hasKind = trackKind !== undefined;
    const isThreadTrack = threadTrack !== undefined && threadTrack;

    // If we don't have any useful information (better than
    // upid/utid) we show the track kind to help with tracking
    // down where this is coming from.
    const kindSuffix = hasKind ? ` (${trackKind})` : '';

    if (isThreadTrack && hasName && hasTid) {
      return `${name} (${tid})`;
    } else if (hasName) {
      return `${name}`;
    } else if (hasUpid && hasPid && hasProcessName) {
      return `${processName} ${pid}`;
    } else if (hasUpid && hasPid) {
      return `Process ${pid}`;
    } else if (hasThreadName && hasTid) {
      return `${threadName} ${tid}`;
    } else if (hasTid) {
      return `Thread ${tid}`;
    } else if (hasUpid) {
      return `upid: ${upid}${kindSuffix}`;
    } else if (hasUtid) {
      return `utid: ${utid}${kindSuffix}`;
    } else if (hasKind) {
      return `Unnamed ${trackKind}`;
    }
    return 'Unknown';
  }

  async findNullTracks(_engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    tracks.push({
      trackKind: NULL_TRACK_KIND,
      trackTags: {
        name: `Null track foo`,
      },
      config: {},
    });

    tracks.push({
      trackKind: NULL_TRACK_KIND,
      trackTags: {
        name: `Null track bar`,
      },
      config: {},
    });
    return tracks;
  }

  async findCpuSchedulingTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const cpus = await queryCpus(engine);
    const tracks = [];
    for (const cpu of cpus) {
      tracks.push({
        trackKind: CPU_SLICE_TRACK_KIND,
        trackTags: {
          cpu,
          isSched: true,
          name: `Cpu ${cpu}`,
        },
        config: {
          cpu,
        },
      });
    }
    return tracks;
  }

  async findCpuFreqTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const cpus = await queryCpus(engine);
    const maxCpuFreqResult = await engine.query(`
      select ifnull(max(value), 0) as freq
      from counter c
      inner join cpu_counter_track t on c.track_id = t.id
      where name = 'cpufreq';
    `);
    const maxCpuFreq = maxCpuFreqResult.firstRow({freq: NUM}).freq;

    const tracks = [];
    for (const cpu of cpus) {
      // Only add a cpu freq track if we have
      // cpu freq data.
      // TODO(hjd): Find a way to display cpu idle
      // events even if there are no cpu freq events.
      const cpuFreqIdleResult = await engine.query(`
      select
        id as cpuFreqId,
        (
          select id
          from cpu_counter_track
          where name = 'cpuidle'
          and cpu = ${cpu}
          limit 1
        ) as cpuIdleId
      from cpu_counter_track
      where name = 'cpufreq' and cpu = ${cpu}
      limit 1;
    `);

      if (cpuFreqIdleResult.numRows() > 0) {
        const row = cpuFreqIdleResult.firstRow({
          cpuFreqId: NUM,
          cpuIdleId: NUM_NULL,
        });
        const freqTrackId = row.cpuFreqId;
        const idleTrackId = row.cpuIdleId === null ? undefined : row.cpuIdleId;

        tracks.push({
          trackKind: CPU_FREQ_TRACK_KIND,
          trackTags: {
            name: `Cpu ${cpu} Frequency`,
            isFreq: true,
            cpu,
          },
          config: {
            cpu,
            maximumValue: maxCpuFreq,
            freqTrackId,
            idleTrackId,
          },
        });
      }
    }
    return tracks;
  }

  async findGlobalAsyncTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const rawGlobalAsyncTracks = await engine.query(`
      with global_tracks as materialized (
        select
          track.id,
          track.name,
          count(1) cnt
        from track
        join slice on slice.track_id = track.id
        where track.type = "track" or track.type = "gpu_track"
        group by 1
        having cnt > 0
      ),
      global_tracks_grouped as (
        select
          track.name,
          group_concat(track.id) as trackIds,
          count(track.id) as trackCount
        from global_tracks track
        group by track.name
      )
      select
        t.name as name,
        t.trackIds as trackIds,
        max_layout_depth(t.trackCount, t.trackIds) as maxDepth
      from global_tracks_grouped AS t
      order by t.name;
    `);
    const it = rawGlobalAsyncTracks.iter({
      name: STR_NULL,
      trackIds: STR,
      maxDepth: NUM,
    });

    for (; it.valid(); it.next()) {
      const name = it.name === null ? undefined : it.name;
      const rawTrackIds = it.trackIds;
      const trackIds = rawTrackIds.split(',').map((v) => Number(v));
      const maxDepth = it.maxDepth;
      const trackKind = ASYNC_SLICE_TRACK_KIND;
      const track = {
        trackKind,
        trackTags: {
          name,
          trackKind,
          isSlice: true,
        },
        config: {
          maxDepth,
          trackIds,
        },
      };
      tracks.push(track);
    }
    return tracks;
  }

  async findGpuFreqTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const numGpus = await queryGpus(engine);
    const maxGpuFreqResult = await engine.query(`
    select ifnull(max(value), 0) as maximumValue
    from counter c
    inner join gpu_counter_track t on c.track_id = t.id
    where name = 'gpufreq';
  `);
    const maximumValue =
        maxGpuFreqResult.firstRow({maximumValue: NUM}).maximumValue;

    const tracks = []
    for (let gpu = 0; gpu < numGpus; gpu++) {
      // Only add a gpu freq track if we have
      // gpu freq data.
      const freqExistsResult = await engine.query(`
        select id
        from gpu_counter_track
        where name = 'gpufreq' and gpu_id = ${gpu}
        limit 1;
      `);
      if (freqExistsResult.numRows() > 0) {
        const trackId = freqExistsResult.firstRow({id: NUM}).id;
        tracks.push({
          trackKind: COUNTER_TRACK_KIND,
          trackTags: {
            name: `Gpu ${gpu} Frequency`,
            gpu,
            isFreq: true,
          },
          config: {
            trackId,
            maximumValue,
          },
        });
      }
    }
    return tracks;
  }

  async findGlobalCounterTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    // Add global or GPU counter tracks that are not bound to any pid/tid.
    const globalCounters = await engine.query(`
    select name, id
    from (
      select name, id
      from counter_track
      where type = 'counter_track'
      union
      select name, id
      from gpu_counter_track
      where name != 'gpufreq'
    )
    order by name
  `);

    const tracks = [];
    const it = globalCounters.iter({
      name: STR,
      id: NUM,
    });

    for (; it.valid(); it.next()) {
      const name = it.name;
      const trackId = it.id;
      tracks.push({
        trackKind: COUNTER_TRACK_KIND,
        trackTags: {
          name,
        },
        config: {
          name,
          trackId,
          scale: getCounterScale(name),
        },
      });
    }
    return tracks;
  }

  async findCpuPerfCounterTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    // Perf counter tracks are bound to CPUs, follow the scheduling and
    // frequency track naming convention ("Cpu N ...").
    // Note: we might not have a track for a given cpu if no data was seen from
    // it. This might look surprising in the UI, but placeholder tracks are
    // wasteful as there's no way of collapsing global counter tracks at the
    // moment.
    const tracks = [];
    const result = await engine.query(`
      select
        printf("Cpu %u %s", cpu, name) as name,
        cpu,
        id
      from perf_counter_track as pct
      order by perf_session_id asc, pct.name asc, cpu asc
  `);

    const it = result.iter({
      name: STR,
      cpu: NUM,
      id: NUM,
    });

    for (; it.valid(); it.next()) {
      const name = it.name;
      const trackId = it.id;
      const cpu = it.cpu;
      tracks.push({
        trackKind: COUNTER_TRACK_KIND,
        trackTags: {
          name,
          cpu,
          isCounter: true,
        },
        config: {
          name,
          trackId,
          scale: getCounterScale(name),
        },
      });
    }
    return tracks;
  }

  hackilyTweakTrackInfo(info: TrackInfo): TrackInfo {
    if (info.trackKind !== COUNTER_TRACK_KIND) {
      return info;
    }

    const scaleConfig = {
      scale: getCounterScale(`${info.trackTags.name}`),
    };
    const config = Object.assign({}, info.config, scaleConfig);
    return Object.assign({}, info, {config});
  }

  async findLogsTrack(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result =
        await engine.query(`select count(1) as cnt from android_logs`);
    const count = result.firstRow({cnt: NUM}).cnt;

    if (count > 0) {
      tracks.push({
        trackKind: ANDROID_LOGS_TRACK_KIND,
        trackTags: {
          name: 'Android logs',
          isLogging: true,
        },
        config: {},
      });
    }
    return tracks;
  }

  async findAnnotationTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const sliceResult = await engine.query(`
      select id, name, upid, group_name
      from annotation_slice_track
      order by name
    `);

    const sliceIt = sliceResult.iter({
      id: NUM,
      name: STR,
      upid: NUM,
      group_name: STR_NULL,
    });

    for (; sliceIt.valid(); sliceIt.next()) {
      const id = sliceIt.id;
      const name = sliceIt.name;

      tracks.push({
        // id: summaryTrackId,
        trackKind: SLICE_TRACK_KIND,
        trackTags: {
          name,
        },
        config: {
          maxDepth: 0,
          namespace: 'annotation',
          trackId: id,
        },
      });
    }

    const counterResult = await engine.query(`
    SELECT
      id,
      name,
      upid,
      min_value as minValue,
      max_value as maxValue
    FROM annotation_counter_track`);

    const counterIt = counterResult.iter({
      id: NUM,
      name: STR,
      upid: NUM,
      minValue: NUM_NULL,
      maxValue: NUM_NULL,
    });

    for (; counterIt.valid(); counterIt.next()) {
      const id = counterIt.id;
      const name = counterIt.name;
      // const upid = counterIt.upid;
      const minimumValue =
          counterIt.minValue === null ? undefined : counterIt.minValue;
      const maximumValue =
          counterIt.maxValue === null ? undefined : counterIt.maxValue;
      tracks.push({
        trackKind: 'CounterTrack',
        trackTags: {
          name,
        },
        config: {
          name,
          namespace: 'annotation',
          trackId: id,
          minimumValue,
          maximumValue,
        },
      });
    }
    return tracks;
  }

  async findThreadStateTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      select
        utid,
        tid,
        upid,
        pid,
        thread.name as threadName
      from
        thread_state
        left join thread using(utid)
        left join process using(upid)
      where utid != 0
      group by utid`);

    const it = result.iter({
      utid: NUM,
      upid: NUM_NULL,
      tid: NUM_NULL,
      pid: NUM_NULL,
      threadName: STR_NULL,
    });
    for (; it.valid(); it.next()) {
      const utid = it.utid;
      const tid = it.tid;
      const upid = it.upid;
      const threadName = it.threadName;
      const trackKind = THREAD_STATE_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          upid,
          utid,
          tid,
          threadName,
          trackKind,
        },
        config: {utid, tid},
      });
    }
    return tracks;
  }

  async findThreadCpuSampleTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      select
        utid,
        tid,
        upid,
        thread.name as threadName
      from
        thread
        join (select utid
            from cpu_profile_stack_sample group by utid
        ) using(utid)
        left join process using(upid)
      where utid != 0
      group by utid`);

    const it = result.iter({
      utid: NUM,
      upid: NUM_NULL,
      tid: NUM_NULL,
      threadName: STR_NULL,
    });
    for (; it.valid(); it.next()) {
      const utid = it.utid;
      const upid = it.upid;
      const threadName = it.threadName;
      tracks.push({
        trackKind: CPU_PROFILE_TRACK_KIND,
        trackTags: {
          name: `${threadName} (CPU Stack Samples)`,
          utid,
          upid,
          threadName,
        },
        config: {utid},
      });
    }
    return tracks;
  }

  async findThreadCounterTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
    select
      thread_counter_track.name as trackName,
      utid,
      upid,
      tid,
      thread.name as threadName,
      thread_counter_track.id as trackId,
      thread.start_ts as startTs,
      thread.end_ts as endTs
    from thread_counter_track
    join thread using(utid)
    left join process using(upid)
    where thread_counter_track.name != 'thread_time'
  `);

    const it = result.iter({
      trackName: STR_NULL,
      utid: NUM,
      upid: NUM_NULL,
      tid: NUM_NULL,
      threadName: STR_NULL,
      startTs: NUM_NULL,
      trackId: NUM,
      endTs: NUM_NULL,
    });
    for (; it.valid(); it.next()) {
      const utid = it.utid;
      const tid = it.tid;
      // const upid = it.upid;
      const trackId = it.trackId;
      const trackName = it.trackName;
      const threadName = it.threadName;
      const startTs = it.startTs === null ? undefined : it.startTs;
      const endTs = it.endTs === null ? undefined : it.endTs;
      const trackKind = COUNTER_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName,
          utid,
          tid,
          trackKind,
          threadName,
          threadTrack: true,
        },
        config: {
          name,
          trackId,
          startTs,
          endTs,
          tid,
        },
      });
    }
    return tracks;
  }

  async findProcessAsyncSliceTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      with process_async_tracks as materialized (
        select
          process_track.upid as upid,
          process_track.name as trackName,
          process.name as processName,
          process.pid as pid,
          group_concat(process_track.id) as trackIds,
          count(1) as trackCount
        from process_track
        left join process using(upid)
        where
            process_track.name is null or
            process_track.name not like "% Timeline"
        group by
          process_track.upid,
          process_track.name
      )
      select
        t.*,
        max_layout_depth(t.trackCount, t.trackIds) as maxDepth
      from process_async_tracks t;
    `);

    const it = result.iter({
      upid: NUM,
      trackName: STR_NULL,
      trackIds: STR,
      processName: STR_NULL,
      pid: NUM_NULL,
      maxDepth: NUM,
    });
    for (; it.valid(); it.next()) {
      const upid = it.upid;
      const trackName = it.trackName;
      const rawTrackIds = it.trackIds;
      const trackIds = rawTrackIds.split(',').map((v) => Number(v));
      const processName = it.processName;
      const pid = it.pid;
      const maxDepth = it.maxDepth;

      const trackKind = ASYNC_SLICE_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName,
          upid,
          pid,
          processName,
        },
        config: {
          trackIds,
          maxDepth,
        },
      });
    }
    return tracks;
  }

  async findActualFramesTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      with process_async_tracks as materialized (
        select
          process_track.upid as upid,
          process_track.name as trackName,
          process.name as processName,
          process.pid as pid,
          group_concat(process_track.id) as trackIds,
          count(1) as trackCount
        from process_track
        left join process using(upid)
        where process_track.name = "Actual Timeline"
        group by
          process_track.upid,
          process_track.name
      )
      select
        t.*,
        max_layout_depth(t.trackCount, t.trackIds) as maxDepth
      from process_async_tracks t;
  `);

    const it = result.iter({
      upid: NUM,
      trackName: STR_NULL,
      trackIds: STR,
      processName: STR_NULL,
      pid: NUM_NULL,
      maxDepth: NUM,
    });
    for (; it.valid(); it.next()) {
      const upid = it.upid;
      const trackName = it.trackName;
      const rawTrackIds = it.trackIds;
      const trackIds = rawTrackIds.split(',').map((v) => Number(v));
      const processName = it.processName;
      const pid = it.pid;
      const maxDepth = it.maxDepth;


      const trackKind = ACTUAL_FRAMES_SLICE_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName,
          upid,
          pid,
          processName,
          trackKind
        },
        config: {
          trackIds,
          maxDepth,
        },
      });
    }
    return tracks;
  }

  async findExpectedFramesTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      with process_async_tracks as materialized (
        select
          process_track.upid as upid,
          process_track.name as trackName,
          process.name as processName,
          process.pid as pid,
          group_concat(process_track.id) as trackIds,
          count(1) as trackCount
        from process_track
        left join process using(upid)
        where process_track.name = "Expected Timeline"
        group by
          process_track.upid,
          process_track.name
      )
      select
        t.*,
        max_layout_depth(t.trackCount, t.trackIds) as maxDepth
      from process_async_tracks t;
  `);

    const it = result.iter({
      upid: NUM,
      trackName: STR_NULL,
      trackIds: STR,
      processName: STR_NULL,
      pid: NUM_NULL,
      maxDepth: NUM,
    });

    for (; it.valid(); it.next()) {
      const upid = it.upid;
      const trackName = it.trackName;
      const rawTrackIds = it.trackIds;
      const trackIds = rawTrackIds.split(',').map((v) => Number(v));
      const processName = it.processName;
      const pid = it.pid;
      const maxDepth = it.maxDepth;

      const trackKind = EXPECTED_FRAMES_SLICE_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName, upid, pid, processName, trackKind,
        },
        config: {
          trackIds,
          maxDepth,
        },
      });
    }
    return tracks;
  }

  async findThreadSliceTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
        select
          thread_track.utid as utid,
          thread_track.id as trackId,
          thread_track.name as trackName,
          EXTRACT_ARG(thread_track.source_arg_set_id,
                      'is_root_in_scope') as isDefaultTrackForScope,
          tid,
          thread.name as threadName,
          max(slice.depth) as maxDepth,
          process.upid as upid
        from slice
        join thread_track on slice.track_id = thread_track.id
        join thread using(utid)
        left join process using(upid)
        group by thread_track.id
  `);

    const it = result.iter({
      utid: NUM,
      trackId: NUM,
      trackName: STR_NULL,
      isDefaultTrackForScope: NUM_NULL,
      tid: NUM_NULL,
      threadName: STR_NULL,
      maxDepth: NUM,
      upid: NUM_NULL,
    });
    for (; it.valid(); it.next()) {
      const utid = it.utid;
      const trackId = it.trackId;
      const trackName = it.trackName;
      const tid = it.tid;
      const threadName = it.threadName;
      const upid = it.upid;
      const maxDepth = it.maxDepth;

      const trackKind = SLICE_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName,
          upid,
          utid,
          tid,
          threadName,
        },
        config: {
          trackId,
          maxDepth,
          tid,
        },
      });

      if (TRACKS_V2_FLAG.get()) {
        const trackKind = 'GenericSliceTrack';
        tracks.push({
          trackKind,
          trackTags: {
            trackKind,
            upid,
            utid,
            tid,
            threadName,
            name: trackName,
          },
          config: {sqlTrackId: trackId},
        });
      }
    }
    return tracks;
  }

  async findProcessCounterTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
    select
      process_counter_track.id as trackId,
      process_counter_track.name as trackName,
      upid,
      process.pid,
      process.name as processName,
      process.start_ts as startTs,
      process.end_ts as endTs
    from process_counter_track
    join process using(upid);
  `);
    const it = result.iter({
      trackId: NUM,
      trackName: STR_NULL,
      upid: NUM,
      pid: NUM_NULL,
      processName: STR_NULL,
      startTs: NUM_NULL,
      endTs: NUM_NULL,
    });
    for (let i = 0; it.valid(); ++i, it.next()) {
      const pid = it.pid;
      const upid = it.upid;
      const trackId = it.trackId;
      const trackName = it.trackName;
      const processName = it.processName;
      const startTs = it.startTs === null ? undefined : it.startTs;
      const endTs = it.endTs === null ? undefined : it.endTs;
      const trackKind = COUNTER_TRACK_KIND;
      tracks.push({
        trackKind,
        trackTags: {
          name: trackName,
          upid,
          pid,
          trackKind,
          processName,
        },
        config: {
          name,
          trackId,
          startTs,
          endTs,
        },
      });
    }
    return tracks;
  }

  async findProcessHeapProfileTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
    select distinct(upid) from heap_profile_allocation
    union
    select distinct(upid) from heap_graph_object
  `);
    for (const it = result.iter({upid: NUM}); it.valid(); it.next()) {
      const upid = it.upid;
      tracks.push({
        trackKind: HEAP_PROFILE_TRACK_KIND,
        trackTags: {
          name: `Heap Profile`,
          upid,
          isProfile: true,
        },
        config: {upid},
      });
    }
    return tracks;
  }

  async findProcessPerfSamplesTracks(engine: EngineProxy): Promise<TrackInfo[]> {
    const tracks = [];
    const result = await engine.query(`
      select distinct upid, pid
      from perf_sample join thread using (utid) join process using (upid)
      where callsite_id is not null
  `);
    for (const it = result.iter({upid: NUM, pid: NUM}); it.valid(); it.next()) {
      const upid = it.upid;
      const pid = it.pid;
      tracks.push({
        trackKind: PERF_SAMPLES_PROFILE_TRACK_KIND,
        trackTags: {
          name: `Callstacks ${pid}`,
          upid,
        },
        config: {upid},
      });
    }
    return tracks;
  }

  private async defineMaxLayoutDepthSqlFunction(): Promise<void> {
    await this.engine.query(`
      select create_function(
        'max_layout_depth(track_count INT, track_ids STRING)',
        'INT',
        '
          select ifnull(iif(
            $track_count = 1,
            (
              select max(depth)
              from slice
              where track_id = cast($track_ids AS int)
            ),
            (
              select max(layout_depth)
              from experimental_slice_layout($track_ids)
            )
          ), 0);
        '
      );
    `);
  }

  async findPotentialTracks(): Promise<TrackInfo[]> {
    // TODO(hjd): This should not be here.
    await this.defineMaxLayoutDepthSqlFunction();

    let promises: Promise<TrackInfo[]>[] = [];
    promises = promises.concat(pluginManager.findPotentialTracks(this.engine));

    if (NULL_TRACKS_FLAG.get()) {
      promises.push(this.findNullTracks(
        this.engine.getProxy('TrackDecider::findNullTracks')
      ));
    }

    console.log("skadjhklsaj");
    promises.push(this.findCpuSchedulingTracks(
        this.engine.getProxy('TrackDecider::findCpuSchedulingTracks')));
    promises.push(this.findCpuFreqTracks(
        this.engine.getProxy('TrackDecider::findCpuFreqTracks')));
    promises.push(this.findGlobalAsyncTracks(
        this.engine.getProxy('TrackDecider::findGlobalAsyncTracks')));
    promises.push(this.findGpuFreqTracks(
        this.engine.getProxy('TrackDecider::findGpuFreqTracks')));
    promises.push(this.findCpuPerfCounterTracks(
        this.engine.getProxy('TrackDecider::findCpuPerfCounterTracks')));
    promises.push(this.findAnnotationTracks(
        this.engine.getProxy('TrackDecider::findAnnotationTracks')));
    promises.push(this.findProcessHeapProfileTracks(
        this.engine.getProxy('TrackDecider::findProcessHeapProfileTracks')));
    if (PERF_SAMPLE_FLAG.get()) {
      promises.push(this.findProcessPerfSamplesTracks(
          this.engine.getProxy('TrackDecider::findProcessPerfSamplesTracks')));
    }
    promises.push(this.findProcessCounterTracks(
        this.engine.getProxy('TrackDecider::findProcessCounterTracks')));
    promises.push(this.findProcessAsyncSliceTracks(
        this.engine.getProxy('TrackDecider::findProcessAsyncSliceTrack')));
    promises.push(this.findActualFramesTracks(
        this.engine.getProxy('TrackDecider::findActualFramesTracks')));
    promises.push(this.findExpectedFramesTracks(
        this.engine.getProxy('TrackDecider::findExpectedFramesTracks')));
    promises.push(this.findThreadCounterTracks(
        this.engine.getProxy('TrackDecider::findThreadCounterTracks')));
    promises.push(this.findThreadStateTracks(
        this.engine.getProxy('TrackDecider::findThreadStateTracks')));
    promises.push(this.findThreadSliceTracks(
        this.engine.getProxy('TrackDecider::findThreadSliceTracks')));
    promises.push(this.findThreadCpuSampleTracks(
        this.engine.getProxy('TrackDecider::findThreadCpuSampleTracks')));
    promises.push(this.findLogsTrack(this.engine.getProxy('TrackDecider::findLogsTrack')));

    // TODO(hjd): Move into plugin API.
    // {
    //  const result = scrollJankDecideTracks(this.engine, (utid, upid) => {
    //  });
    //  if (result !== null) {
    //    const {tracksToAdd} = await result;
    //    tracks.push(...tracksToAdd);
    //  }
    // }

    const tracks = [];
    const infoArrays: Array<TrackInfo[]> = await Promise.all(promises);
    for (const infos of infoArrays) {
      for (let info of infos) {
        info = this.hackilyTweakTrackInfo(info);
        tracks.push(info);
      }
    }

    return tracks;
  }

  async decideTracks(): Promise<DeferredAction[]> {
    const infos = await this.findPotentialTracks();
    const tracks = sortTracks(infos);

    // TODO(hjd): Remove this conversion code.
    // I don't want to make the current change any larger than it
    // already is so for now convert back from the tree to the current
    // state structure.
    const actions: DeferredAction<{}>[] = [];
    const engineId = this.engineId;
    function convertToAction(node: Tree<TrackInfo>, trackGroup: string): void {
      if (isLeaf(node)) {
        const name = TrackDecider.getTrackName(node.trackTags);
        actions.push(Actions.addTrack({
          engineId,
          name,
          config: node.config,
          kind: node.trackKind,
          trackGroup,
        }));
      } else if (node.length > 0) {
        const newTrackGroupId = uuidv4();
        actions.push(Actions.addTrackGroup({
          engineId,
          name: "Track Group",
          id: newTrackGroupId,
          collapsed: true,
        }));
        node.forEach((n) => convertToAction(n, newTrackGroupId));
      }
    }

    if (isLeaf(tracks)) {
      convertToAction(tracks, SCROLLING_TRACK_GROUP);
    } else {
      for (const subTree of tracks) {
        convertToAction(subTree, SCROLLING_TRACK_GROUP);
      }
    }

    return actions;
  }
}
