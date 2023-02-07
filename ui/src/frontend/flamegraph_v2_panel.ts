import {Children} from 'mithril';

import {perfetto} from '../gen/protos';

import {BottomTab, bottomTabRegistry, NewBottomTabArgs} from './bottom_tab';
import {FlamegraphV2} from './flamegraph_v2';

import RawFlamegraphData = perfetto.protos.FlamegraphData;

interface FlamegraphV2TabConfig {
  data: Uint8Array
}

export class FlamegraphV2Tab extends BottomTab<FlamegraphV2TabConfig> {
  static readonly kind = 'org.perfetto.FlamegraphV2Tab';

  static create(args: NewBottomTabArgs): FlamegraphV2Tab {
    return new FlamegraphV2Tab(args);
  }

  constructor(args: NewBottomTabArgs) {
    super(args);
    const rawData = RawFlamegraphData.decode(this.config.data);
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
    return 'Flamegraph V2';
  }
}

bottomTabRegistry.register(FlamegraphV2Tab);
