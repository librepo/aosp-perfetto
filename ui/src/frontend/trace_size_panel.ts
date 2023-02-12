import {Children} from 'mithril';

import {BLOB_NULL} from '../common/query_result';
import {perfetto} from '../gen/protos';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {FlamegraphV2} from './flamegraph_v2';

import RawFlamegraphData = perfetto.protos.FlamegraphData;
import {BlobUtils} from './blob_utils';

interface TraceSizeTabConfig {}

export class TraceSizeTab extends BottomTab<TraceSizeTabConfig> {
  static readonly kind = 'org.perfetto.TraceSizeTab';

  static create(args: NewBottomTabArgs): TraceSizeTab {
    return new TraceSizeTab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    this.loading = false;
    this.loadData();
  }

  async loadData(): Promise<void> {
    this.loading = true;
    const queryResult = await this.engine.query(`
        WITH
        R AS (
          SELECT
            c.size AS self_size,
            CAT_STACKS(p.field_name, p.field_type) AS stack,
            p.parent_id AS parent_id
          FROM EXPERIMENTAL_PROTO_CONTENT AS c
          LEFT JOIN EXPERIMENTAL_PROTO_PATH AS p
          WHERE c.path_id = p.id
          UNION ALL
          SELECT
            c.self_size AS self_size,
            CAT_STACKS(p.field_name, p.field_type, c.stack)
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
      contents: BLOB_NULL,
    });

    if (row.contents) {
      const rawData = BlobUtils.extractFlamegraph(row.contents);
      if (rawData) {
        this.flamegraph =
            new FlamegraphV2(RawFlamegraphData.decode(rawData), 0);
      }
    }
    this.loading = false;
  }

  flamegraph?: FlamegraphV2;
  loading: boolean;

  renderTabCanvas() {}

  viewTab(): void|Children {
    if (this.loading) {
      return m('h2', 'Loading');
    } else if (!this.flamegraph) {
      return m('h2', 'No data');
    }
    return this.flamegraph.render();
  }

  getTitle(): string {
    return 'Trace size';
  }
}

bottomTabRegistry.register(TraceSizeTab);
