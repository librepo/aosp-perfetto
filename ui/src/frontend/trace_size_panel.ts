import {Children} from 'mithril';

import {BLOB} from '../common/query_result';
import {perfetto} from '../gen/protos';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {FlamegraphV2} from './flamegraph_v2';

import RawFlamegraphData = perfetto.protos.FlamegraphData;

interface TraceSizeTabConfig {}

export class TraceSizeTab extends BottomTab<TraceSizeTabConfig> {
  static readonly kind = 'org.perfetto.TraceSizeTab';

  static create(args: NewBottomTabArgs): TraceSizeTab {
    return new TraceSizeTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);

    this.loadData();
  }

  async loadData(): Promise<void> {
    const queryResult = await this.engine.query(`
        WITH
        R AS (
          SELECT
            c.size AS self_size,
            CAT_FRAMES(TO_FRAME(p.field_name), TO_FRAME(p.field_type)) AS stack,
            p.parent_id AS parent_id
          FROM EXPERIMENTAL_PROTO_CONTENT AS c
          LEFT JOIN EXPERIMENTAL_PROTO_PATH AS p
          WHERE c.path_id = p.id
          UNION ALL
          SELECT
            c.self_size AS self_size,
            CAT_FRAMES(TO_FRAME(p.field_name), TO_FRAME(p.field_type), c.stack)
              AS stack,
            p.parent_id AS parent_id
          FROM EXPERIMENTAL_PROTO_PATH AS p, R AS c
          WHERE p.id = c.parent_id
        )
      SELECT FLAMEGRAPH(stack, self_size) AS contents
      FROM R
      WHERE parent_id IS NULL;
    `);

    const row = queryResult.firstRow({
      contents: BLOB,
    });

    const rawData = RawFlamegraphData.decode(row.contents);
    this.flamegraph = new FlamegraphV2(rawData, 0);
  }

  flamegraph?: FlamegraphV2;

  renderTabCanvas() {}

  viewTab(): void|Children {
    if (!this.flamegraph) {
      return m('h2', 'Loading');
    }
    return this.flamegraph.render();
  }

  getTitle(): string {
    return 'Trace size';
  }
}

bottomTabRegistry.register(TraceSizeTab);
