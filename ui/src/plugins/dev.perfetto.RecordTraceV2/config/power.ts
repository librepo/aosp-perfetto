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

import protos from '../../../protos';
import {
  bindToFtraceEvents,
  RecordConfigProbe,
  RecordConfigSection,
} from './config_interfaces';
import {TraceConfigBuilder} from './trace_config_builder';
import {POLL_INTERVAL_SLIDER, Slider} from './widgets/slider';

export function powerRecordSection(): RecordConfigSection {
  return {
    id: 'power',
    title: 'Power',
    subtitle: 'Battery and other energy counters',
    icon: 'battery_charging_full',
    probes: [powerRails(), powerVoltages()],
  };
}

function powerRails(): RecordConfigProbe {
  const ANDROID_POWER_DS = 'android.power';
  const self = {
    id: 'power_rails',
    image: 'rec_battery_counters.png',
    title: 'Battery drain & power rails',
    description:
      'Polls charge counters and instantaneous power draw from ' +
      'the battery power management IC and the power rails from ' +
      'the PowerStats HAL.',
    docsLink: 'https://perfetto.dev/docs/data-sources/battery-counters',
    settings: {pollMs: new Slider(POLL_INTERVAL_SLIDER)},
    save: function (tc: TraceConfigBuilder) {
      tc.addDataSource(ANDROID_POWER_DS).androidPowerConfig = {
        batteryPollMs: self.settings.pollMs.value,
        collectPowerRails: true,
        batteryCounters: [
          protos.AndroidPowerConfig.BatteryCounters
            .BATTERY_COUNTER_CAPACITY_PERCENT,
          protos.AndroidPowerConfig.BatteryCounters.BATTERY_COUNTER_CHARGE,
          protos.AndroidPowerConfig.BatteryCounters.BATTERY_COUNTER_CURRENT,
        ],
      };
    },
    load: function (tc: TraceConfigBuilder): boolean {
      const cfg = tc.getDataSource(ANDROID_POWER_DS);
      if (cfg === undefined) return false;
      self.settings.pollMs.setValue(cfg.androidPowerConfig?.batteryPollMs);
      return true;
    },
  };
  return self;
}

function powerVoltages(): RecordConfigProbe {
  const self = {
    id: 'power_voltages',
    image: 'rec_board_voltage.png',
    title: 'Board voltages & frequencies',
    description: 'Tracks voltage and frequency changes from board sensors',
    ...bindToFtraceEvents([
      'regulator/regulator_set_voltage',
      'regulator/regulator_set_voltage_complete',
      'power/clock_enable',
      'power/clock_disable',
      'power/clock_set_rate',
      'power/suspend_resume',
    ]),
  };
  return self;
}
