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

export const CPU_SECTION: RecordConfigSection = {
  id: 'cpu',
  title: 'CPU',
  subtitle: 'CPU usage, scheduling, wakeups',
  icon: 'subtitles',
  probes: [
    {
      id: 'cpu_usage',
      image: 'rec_cpu_coarse.png',
      title: 'Coarse CPU usage counter',
      description:
        'Lightweight polling of CPU usage counters via /proc/stat. ' +
        'Allows to periodically monitor CPU usage.',
      settings: [pollIntervalSlider('poll_ms')],
    },
    {
      id: 'cpu_sched',
      image: 'rec_cpu_fine.png',
      title: 'Scheduling details',
      description: 'Enables high-detailed tracking of scheduling events',
    },
    {
      id: 'cpu_freq',
      image: 'rec_cpu_freq.png',
      title: 'CPU frequency and idle states',
      description:
        'Records cpu frequency and idle state changes via ftrace and sysfs',
      settings: [pollIntervalSlider('poll_ms')],
    },
    {
      id: 'cpu_syscalls',
      image: 'rec_syscalls.png',
      title: 'Syscalls',
      description:
        'Tracks the enter and exit of all syscalls. On Android' +
        'requires a userdebug or eng build.',
    },
  ],
};
