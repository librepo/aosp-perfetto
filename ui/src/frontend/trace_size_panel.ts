import {Children} from 'mithril';

import {BLOB} from '../common/query_result';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {
  Flamegraph,
  FlamegraphData,
  FlamegraphState,
  fromFlamegraphProto
} from './flamegraph_v2';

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
     SELECT get_trace_contents_flamegraph() as contents;
    `);

    const row = queryResult.firstRow({
      contents: BLOB,
    });

    this.flamegraphData = fromFlamegraphProto(row.contents);
  }

  flamegraphData?: FlamegraphData;
  flamegraphState: FlamegraphState = {};

  renderTabCanvas() {}

  viewTab(): void|Children {
    if (!this.flamegraphData) {
      return m('h2', 'Loading');
    }
    return m(Flamegraph, {
      data: this.flamegraphData,
      state: this.flamegraphState,
    });
  }

  getTitle(): string {
    return 'Trace size';
  }
}

bottomTabRegistry.register(TraceSizeTab);
