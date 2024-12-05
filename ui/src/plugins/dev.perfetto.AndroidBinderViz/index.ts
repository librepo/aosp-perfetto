import {STR} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {createQueryCounterTrack} from '../../components/tracks/query_counter_track';
import {Trace} from '../../public/trace';
import {MetricVisualisation} from '../../public/plugin';
import {PerfettoPlugin} from '../../public/plugin';
import {TrackNode} from '../../public/workspace';

// SQL Query Templates
const SQL_TEMPLATES = {
  GET_SERVER_PROCESSES: `
    SELECT server_process
    FROM android_binder_txns
    WHERE server_process IS NOT NULL
    GROUP BY server_process
    ORDER BY server_process;
  `,
  GET_INTERFACES: (serverProcess: string) => `
    SELECT interface
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface IS NOT NULL
    GROUP BY server_process, interface
    ORDER BY interface;
  `,
  GET_AIDL_NAMES: (serverProcess: string, interfaceName: string) => `
    SELECT aidl_name
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface = '${interfaceName}'
    GROUP BY server_process, aidl_name
    ORDER BY aidl_name;
  `,
  GET_CLIENT_PROCESSES: (serverProcess: string, interfaceName: string, aidlName: string) => `
    SELECT client_process
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface = '${interfaceName}'
    AND aidl_name = '${aidlName}'
    GROUP BY server_process, aidl_name, client_process
    ORDER BY client_process;
  `,
  GET_CLIENT_THREADS: (serverProcess: string, interfaceName: string, aidlName: string, clientProcess: string) => `
    SELECT
      client_thread || ' [' || client_tid || ']' as client_thread
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface = '${interfaceName}'
    AND aidl_name = '${aidlName}'
    AND client_process = '${clientProcess}'
    GROUP BY server_process, aidl_name, client_process, client_thread, client_tid
    ORDER BY client_thread;
  `,
  // Template for transaction count queries for counter tracks (non-leaf nodes)
  GET_TXN_COUNT_COUNTER: (params: {
    filterName: string,
    filterValue: string,
    additionalFilters?: string[],
  }) => {
    const filters = [`${params.filterName} = '${params.filterValue}'`]
      .concat(params.additionalFilters || [])
      .join(' AND ');
    return `
      SELECT ts, value FROM
      intervals_overlap_count
      !((
        SELECT client_ts AS ts, client_dur AS dur
        FROM android_binder_txns
        WHERE ${filters}
      ), ts, dur)
    `;
  },
  // Template for transaction queries for leaf nodes (client threads)
  GET_TXN_SLICES: (params: {
    filterName: string,
    filterValue: string,
    additionalFilters?: string[],
  }) => {
    // If this is for client_thread, we need to match against the constructed thread name
    const isThreadFilter = params.filterName === 'client_thread';
    const filters = (isThreadFilter ?
      [`client_thread || ' [' || client_tid || ']' = '${params.filterValue}'`] :
      [`${params.filterName} = '${params.filterValue}'`])
      .concat(params.additionalFilters || [])
      .join(' AND ');
    return `
      SELECT
        ts,
        dur,
        aidl_name || ' blocked on ' || reason name
      FROM android_binder_client_server_breakdown
      JOIN android_binder_txns USING(binder_txn_id)
      WHERE ${filters}
      ORDER BY ts
    `;
  }
};

const VEGA_LITE_SPEC = {
  "$schema": "https://vega.github.io/schema/vega-lite/v5.json",
  "width": "container",
  "height": 300,
  "description": ".",
  "data": {
    "name": "metric"
  },
  "mark": "bar",
  "encoding": {
    "x": {"field": "client_process", "type": "nominal"},
    "y": {"field": "client_dur", "aggregate": "max"}
  }
};

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.AndroidBinderVizPlugin';

  static metricVisualisations(): MetricVisualisation[] {
    return [{
      metric: 'android_binder',
      spec: JSON.stringify(VEGA_LITE_SPEC),
      path: ['android_binder', 'unaggregated_txn_breakdown'],
    }];
  }

  private async createCounterTrack(
    ctx: Trace,
    sqlSource: string,
    uri: string,
    title: string,
  ): Promise<TrackNode> {
    const track = await createQueryCounterTrack({
      trace: ctx,
      uri,
      data: {
        sqlSource,
      },
      columns: {
        ts: 'ts',
        value: 'value'
      }
    });

    ctx.tracks.registerTrack({
      uri,
      title,
      track,
    });

    return new TrackNode({title, uri, sortOrder: -6});
  }

  private async createSliceTrack(
    ctx: Trace,
    sqlSource: string,
    uri: string,
    title: string,
  ): Promise<TrackNode> {
    const track = await createQuerySliceTrack({
      trace: ctx,
      uri,
      data: {
        sqlSource,
        columns: ['ts', 'dur', 'name'],
      },
    });

    ctx.tracks.registerTrack({
      uri,
      title,
      track,
    });

    return new TrackNode({title, uri, sortOrder: -6});
  }

  private async buildTrackHierarchy(
    ctx: Trace,
    parent: TrackNode,
    sqlQuery: string,
    uriPrefix: string,
    titlePrefix: string,
    currentFilters: {[key: string]: string} = {},
    isLeaf: boolean = false,
    childBuilder?: (parentTrack: TrackNode, itemValue: string, itemUri: string, allFilters: {[key: string]: string}) => Promise<void>
  ): Promise<void> {
    const result = await ctx.engine.query(sqlQuery);
    const items = result.iter({[titlePrefix]: STR});

    for (let it = items; it.valid(); it.next()) {
      const itemValue = it[titlePrefix];
      const itemUri = `${uriPrefix}/${itemValue}`;
      const allFilters = { ...currentFilters, [titlePrefix]: itemValue };
      const filtersList = Object.entries(allFilters).map(([key, value]) => `${key} = '${value}'`);

      let track;
      if (isLeaf) {
        // Use slice track for leaf nodes (client threads)
        const trackSql = SQL_TEMPLATES.GET_TXN_SLICES({
          filterName: titlePrefix,
          filterValue: itemValue,
          additionalFilters: filtersList.slice(0, -1),
        });
        track = await this.createSliceTrack(
          ctx,
          trackSql,
          itemUri,
          `${titlePrefix}: ${itemValue}`
        );
      } else {
        // Use counter track for non-leaf nodes
        const trackSql = SQL_TEMPLATES.GET_TXN_COUNT_COUNTER({
          filterName: titlePrefix,
          filterValue: itemValue,
          additionalFilters: filtersList.slice(0, -1),
        });
        track = await this.createCounterTrack(
          ctx,
          trackSql,
          itemUri,
          `${titlePrefix}: ${itemValue}`
        );
      }

      parent.addChildLast(track);

      if (childBuilder) {
        await childBuilder(track, itemValue, itemUri, allFilters);
      }
    }
  }

  async onTraceLoad(ctx: Trace): Promise<void> {
    await ctx.engine.query(`
      INCLUDE PERFETTO MODULE android.binder;
      INCLUDE PERFETTO MODULE android.binder_breakdown;
      INCLUDE PERFETTO MODULE intervals.overlap;
    `);

    const trackSql = `
      SELECT ts, value FROM
      intervals_overlap_count
      !((
        SELECT client_ts AS ts, client_dur AS dur
        FROM android_binder_txns
      ), ts, dur)
    `;

    const rootTrack = await this.createCounterTrack(
      ctx,
      trackSql,
      'all_binder_txns',
      `All binder txns`
    );

    // Start with server processes
    await this.buildTrackHierarchy(
      ctx,
      rootTrack,
      SQL_TEMPLATES.GET_SERVER_PROCESSES,
      'server',
      'server_process',
      {},
      false, // not a leaf node
      async (serverTrack, serverProcess, serverUri, serverFilters) => {
        // Build interface hierarchy
        await this.buildTrackHierarchy(
          ctx,
          serverTrack,
          SQL_TEMPLATES.GET_INTERFACES(serverProcess),
          `interface/${serverUri}`,
          'interface',
          serverFilters,
          false, // not a leaf node
          async (interfaceTrack, interfaceName, interfaceUri, interfaceFilters) => {
            // Build AIDL name hierarchy
            await this.buildTrackHierarchy(
              ctx,
              interfaceTrack,
              SQL_TEMPLATES.GET_AIDL_NAMES(serverProcess, interfaceName),
              `aidl/${interfaceUri}`,
              'aidl_name',
              interfaceFilters,
              false, // not a leaf node
              async (aidlTrack, aidlName, aidlUri, aidlFilters) => {
                // Build client process hierarchy
                await this.buildTrackHierarchy(
                  ctx,
                  aidlTrack,
                  SQL_TEMPLATES.GET_CLIENT_PROCESSES(serverProcess, interfaceName, aidlName),
                  `client/${aidlUri}`,
                  'client_process',
                  aidlFilters,
                  false, // not a leaf node
                  async (clientTrack, clientProcess, clientUri, clientFilters) => {
                    // Build client thread hierarchy (leaf nodes)
                    await this.buildTrackHierarchy(
                      ctx,
                      clientTrack,
                      SQL_TEMPLATES.GET_CLIENT_THREADS(serverProcess, interfaceName, aidlName, clientProcess),
                      `thread/${clientUri}`,
                      'client_thread',
                      clientFilters,
                      true // leaf node
                    );
                  }
                );
              }
            );
          }
        );
      }
    );

    // Add the root track to the workspace
    ctx.workspace.addChildInOrder(rootTrack);
  }
}
