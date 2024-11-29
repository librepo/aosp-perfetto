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

import RecordingV1Plugin from '../dev.perfetto.RecordTrace';
import {bindMithrilAttrs} from '../../base/mithril_utils';
import {App} from '../../public/app';
import {PerfettoPlugin} from '../../public/plugin';
import {AdbWebsocketTargetProvider} from './adb/websocket/adb_websocket_target_provider';
import {AdbWebusbTargetProvider} from './adb/webusb/adb_webusb_target_provider';
import {ChromeExtensionTargetProvider} from './chrome/chrome_extension_target_provider';
import {androidRecordSection} from './config/android';
import {cpuRecordSection} from './config/cpu';
import {gpuRecordSection} from './config/gpu';
import {powerRecordSection} from './config/power';
import {RecordPageV2} from './record_page';
import {RecordingManager} from './recording_manager';
import {TracedWebsocketTargetProvider} from './traced_over_websocket/traced_websocket_provider';
import {memoryRecordSection} from './config/memory';
import {advancedRecordSection} from './config/advanced';
import {stackSamplingRecordSection} from './config/stack_sampling';
import {chromeRecordSection} from './config/chrome';

/**
 * TODOs:
 * - Remember last config + save/restore configs
 * - Improve recording UX (maybe make modal?)
 * - Add small recording widget on top to keep track of status
 * - Always enable proc poller on Linux/Android
 * - Filter data sources for chrome target
 * - Long trace should either work or show instructions
 * - CMDline instruction should have perfetto invocation + link to docs
 * - Retain memory of platform + target
 * - Add compression option
 * - Chrome traces are always compressed (looks surprising when the size is small)
 * - DOuble check chrome tracing logic
 */

export default class implements PerfettoPlugin {
  static readonly id = 'dev.perfetto.RecordTraceV2';
  static readonly dependencies = [RecordingV1Plugin];
  private static recordingMgr?: RecordingManager;

  static onActivate(app: App) {
    if (!RecordingV1Plugin.useRecordingV2) return;
    app.sidebar.addMenuItem({
      section: 'navigation',
      text: 'Record new trace (V2)',
      href: '#!/record',
      icon: 'fiber_smart_record',
      sortOrder: 2,
    });
    app.pages.registerPage({
      route: '/record',
      traceless: true,
      page: bindMithrilAttrs(RecordPageV2, {
        getRecordingManager: this.getRecordingManager.bind(this, app),
      }),
    });
  }

  // Lazily initialize the RecordingManager at first call. This is to prevent
  // providers to connect to sockets / devtools (which in turn can trigger
  // security UX in the browser) before the user has even done anything.
  private static getRecordingManager(app: App): RecordingManager {
    if (this.recordingMgr === undefined) {
      this.recordingMgr = new RecordingManager(app);
      (window as {recMgr?: RecordingManager}).recMgr = this.recordingMgr;
      this.recordingMgr.registerProvider(new AdbWebusbTargetProvider());
      this.recordingMgr.registerProvider(new AdbWebsocketTargetProvider());
      const chromeProvider = new ChromeExtensionTargetProvider();
      this.recordingMgr.registerProvider(chromeProvider);
      this.recordingMgr.registerProvider(new TracedWebsocketTargetProvider());
      this.recordingMgr.recordConfig.registerSections(
        cpuRecordSection(),
        gpuRecordSection(),
        powerRecordSection(),
        memoryRecordSection(),
        androidRecordSection(),
        stackSamplingRecordSection(),
        chromeRecordSection(() => chromeProvider.getChromeCategories()),
        advancedRecordSection(),
      );
    }
    return this.recordingMgr;
  }
}
