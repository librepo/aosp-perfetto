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

import {RecordConfigSection} from './config_interfaces';
import {pollIntervalSlider} from './widgets/slider';

export const POWER_SECTION: RecordConfigSection = {
  id: 'power',
  title: 'Power',
  subtitle: 'Battery and other energy counters',
  icon: 'battery_charging_full',
  probes: [
    {
      id: 'power_rails',
      image: 'rec_battery_counters.png',
      title: 'Battery drain & power rails',
      description:
        'Polls charge counters and instantaneous power draw from ' +
        'the battery power management IC and the power rails from ' +
        'the PowerStats HAL.',
      docsLink: 'https://perfetto.dev/docs/data-sources/battery-counters',
      settings: [pollIntervalSlider('poll_ms')],
    },
    {
      id: 'power_voltages',
      image: 'rec_board_voltage.png',
      title: 'Board voltages & frequencies',
      description: 'Tracks voltage and frequency changes from board sensors',
    },
  ],
};
