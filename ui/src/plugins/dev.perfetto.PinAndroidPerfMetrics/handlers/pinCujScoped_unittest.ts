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

import {CujScopedMetricData} from './metricUtils';
import {match} from './pinCujScoped';

const METRICS = [
  'perfetto_cuj_systemui-NOTIFICATION_SHADE_EXPAND_COLLAPSE::Expand-timeline_metrics-missed_app_frames-mean',
  'perfetto_cuj_systemui-SHADE_DIALOG_OPEN::internet-timeline_metrics-missed_sf_frames-mean',
  'perfetto_cuj_launcher-RECENTS_SCROLLING-counter_metrics-missed_sf_frames-mean',
];

const METRICS_PARSED: CujScopedMetricData[] = [
  {
    process: 'com.android.systemui',
    cujName: 'NOTIFICATION_SHADE_EXPAND_COLLAPSE::Expand',
    jankType: 'app_frames',
  },
  {
    process: 'com.android.systemui',
    cujName: 'SHADE_DIALOG_OPEN::internet',
    jankType: 'sf_frames',
  },
  {
    process: 'com.google.android.apps.nexuslauncher',
    cujName: 'RECENTS_SCROLLING',
    jankType: 'sf_frames',
  },
];

describe('metricDataParser', () => {
  it('parses metrics and returns expected data', () => {
    for (let i = 0; i < METRICS.length; i++) {
      const metric = METRICS[i];
      const parsedData = match(metric);

      expect(parsedData).toBeDefined();

      if (parsedData) {
        expect(parsedData).toEqual(METRICS_PARSED[i]);
      }
    }
  });
});
