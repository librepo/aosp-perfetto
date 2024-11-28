// Copyright (C) 2024 The Android Open Source Project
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

import {RecordConfigSection, RecordConfigProbe} from './config_interfaces';
import {TraceConfigBuilder} from './trace_config_builder';
import {POLL_INTERVAL_SLIDER, Slider} from './widgets/slider';

export function androidRecordSection(): RecordConfigSection {
  return {
    id: 'android',
    title: 'Android apps & svcs',
    subtitle: 'Android-specific data sources',
    icon: 'android',
    probes: [netTracing()],
  };
}

function netTracing(): RecordConfigProbe {
  const DS_NAME = 'android.network_packets';
  const self = {
    id: 'network_tracing',
    title: 'Network Tracing',
    description:
      'Records detailed information on network packets. ' +
      'Requires Android 14 (U) or above',
    settings: {pollMs: new Slider(POLL_INTERVAL_SLIDER)},
    save: function (tc: TraceConfigBuilder) {
      tc.addDataSource(DS_NAME).networkPacketTraceConfig = {
        pollMs: self.settings.pollMs.value,
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      const cfg = tc.getDataSource(DS_NAME);
      if (cfg === undefined) return false;
      self.settings.pollMs.setValue(cfg.networkPacketTraceConfig?.pollMs);
      return true;
    },
  };
  return self;
}
