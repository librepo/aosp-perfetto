import {Children} from 'mithril';

import {BLOB} from '../common/query_result';
import {perfetto} from '../gen/protos';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {Flamegraph} from './flamegraph_v2';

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
     SELECT get_trace_contents_flamegraph() as contents;
    `);

    const row = queryResult.firstRow({
      contents: BLOB,
    });

    const rawData = RawFlamegraphData.decode(row.contents);
    this.flamegraph = new Flamegraph(rawData, 0);
  }

  flamegraph?: Flamegraph;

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
