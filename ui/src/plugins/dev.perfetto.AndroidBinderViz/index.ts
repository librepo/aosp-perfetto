import {STR} from '../../trace_processor/query_result';
import {createQuerySliceTrack} from '../../components/tracks/query_slice_track';
import {Trace} from '../../public/trace';
import {MetricVisualisation} from '../../public/plugin';
import {PerfettoPlugin} from '../../public/plugin';
import {TrackNode} from '../../public/workspace';

// SQL Query Templates
const SQL_TEMPLATES = {
  GET_SERVER_PROCESSES: `
    SELECT DISTINCT server_process
    FROM android_binder_txns
    WHERE aidl_name IS NOT NULL
    ORDER BY server_process;
  `,

  GET_INTERFACES: (serverProcess: string) => `
    SELECT DISTINCT interface
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND aidl_name IS NOT NULL
    ORDER BY interface;
  `,

  GET_AIDL_NAMES: (serverProcess: string, interfaceName: string) => `
    SELECT DISTINCT aidl_name
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface = '${interfaceName}'
    ORDER BY aidl_name;
  `,

  GET_CLIENT_PROCESSES: (serverProcess: string, interfaceName: string, aidlName: string) => `
    SELECT DISTINCT client_process
    FROM android_binder_txns
    WHERE server_process = '${serverProcess}'
    AND interface = '${interfaceName}'
    AND aidl_name = '${aidlName}'
    ORDER BY client_process;
  `,

  // Template for transaction count queries with different filters
  GET_TXN_COUNT: (params: {
    filterName: string,
    filterValue: string,
    additionalFilters?: string[],
    displayPrefix?: string
  }) => {
    const filters = [`${params.filterName} = '${params.filterValue}'`]
      .concat(params.additionalFilters || [])
      .join(' AND ');

    const displayName = params.displayPrefix ?
      `'${params.displayPrefix}: ' || '${params.filterValue}'` :
      `'${params.filterValue}'`;

    return `
      SELECT ts, dur, name FROM (
        SELECT
          value,
          ts,
          lead(ts) OVER (ORDER BY ts) - ts AS dur,
          ${displayName} || ' txns count' || ' : ' || value AS name
        FROM intervals_overlap_count
        !((
          SELECT client_ts AS ts, client_dur AS dur
          FROM android_binder_txns
          WHERE ${filters}
        ), ts, dur)
      ) WHERE value != 0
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

  private async createTrack(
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
    childBuilder?: (parentTrack: TrackNode, itemValue: string, itemUri: string, allFilters: {[key: string]: string}) => Promise<void>
  ): Promise<void> {
    const result = await ctx.engine.query(sqlQuery);
    const items = result.iter({[titlePrefix]: STR});

    for (let it = items; it.valid(); it.next()) {
      const itemValue = it[titlePrefix];
      const itemUri = `${uriPrefix}/${itemValue}`;
      const allFilters = { ...currentFilters, [titlePrefix]: itemValue };

      const filtersList = Object.entries(allFilters).map(([key, value]) => `${key} = '${value}'`);

      const trackSql = SQL_TEMPLATES.GET_TXN_COUNT({
        filterName: titlePrefix,
        filterValue: itemValue,
        additionalFilters: filtersList.slice(0, -1),
        displayPrefix: titlePrefix
      });

      const track = await this.createTrack(
        ctx,
        trackSql,
        itemUri,
        `${titlePrefix}: ${itemValue}`
      );

      parent.addChildLast(track);

      if (childBuilder) {
        await childBuilder(track, itemValue, itemUri, allFilters);
      }
    }
  }

  async onTraceLoad(ctx: Trace): Promise<void> {
    await ctx.engine.query(`
      include perfetto module android.binder;
      INCLUDE PERFETTO MODULE intervals.overlap;
    `);

    // Create a root track node for binder visualization
    const rootTrack = new TrackNode({
      title: 'Android Binder Visualization',
      uri: 'android_binder_viz_root',
      sortOrder: -6
    });

    // Start with server processes
    await this.buildTrackHierarchy(
      ctx,
      rootTrack,  // Use rootTrack instead of workspace
      SQL_TEMPLATES.GET_SERVER_PROCESSES,
      'server',
      'server_process',
      {},
      async (serverTrack, serverProcess, serverUri, serverFilters) => {
        // Build interface hierarchy
        await this.buildTrackHierarchy(
          ctx,
          serverTrack,
          SQL_TEMPLATES.GET_INTERFACES(serverProcess),
          `interface/${serverUri}`,
          'interface',
          serverFilters,
          async (interfaceTrack, interfaceName, interfaceUri, interfaceFilters) => {
            // Build AIDL name hierarchy
            await this.buildTrackHierarchy(
              ctx,
              interfaceTrack,
              SQL_TEMPLATES.GET_AIDL_NAMES(serverProcess, interfaceName),
              `aidl/${interfaceUri}`,
              'aidl_name',
              interfaceFilters,
              async (aidlTrack, aidlName, aidlUri, aidlFilters) => {
                // Build client process hierarchy
                await this.buildTrackHierarchy(
                  ctx,
                  aidlTrack,
                  SQL_TEMPLATES.GET_CLIENT_PROCESSES(serverProcess, interfaceName, aidlName),
                  `client/${aidlUri}`,
                  'client_process',
                  aidlFilters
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
