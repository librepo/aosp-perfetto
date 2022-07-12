// Copyright (C) 2022 The Android Open Source Project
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

import {ChromeTracedTracingSession} from '../chrome_traced_tracing_session';
import {RecordingError} from '../recording_error_handling';
import {
  ChromeTargetInfo,
  OnTargetChangeCallback,
  RecordingTargetV2,
  TracingSession,
  TracingSessionListener,
} from '../recording_interfaces_v2';

export const EXTENSION_ID = 'lfmkphfpdbjijhpomgecfikhfohaoine';
export const EXTENSION_URL =
    `https://chrome.google.com/webstore/detail/perfetto-ui/${EXTENSION_ID}`;
export const EXTENSION_NAME = 'Chrome extension';
export const EXTENSION_NOT_INSTALLED =
    `To trace Chrome from the Perfetto UI, you need to install our 
    ${EXTENSION_URL} and then reload this page.`;

export class ChromeTarget implements RecordingTargetV2 {
  onTargetChange?: OnTargetChangeCallback;
  private chromeCategories?: string[];
  // We only check the connection once at the beginning to:
  // a) Avoid creating a 'Port' object every time 'getInfo' is called
  // b) When a new Port is created, the extension start communicated with it
  // and leaves asside the old Port objects, so this would break any ongoing
  // tracing session.
  private isExtensionInstalled: boolean =
      !!chrome.runtime.connect(EXTENSION_ID);

  constructor(private name: string, private targetType: 'CHROME'|'CHROME_OS') {}

  getInfo(): ChromeTargetInfo {
    return {
      targetType: this.targetType,
      name: this.name,
      isExtensionInstalled: this.isExtensionInstalled,
      dataSources:
          [{name: 'chromeCategories', descriptor: this.chromeCategories}],
    };
  }

  async createTracingSession(tracingSessionListener: TracingSessionListener):
      Promise<TracingSession> {
    if (!chrome.runtime) {
      throw new RecordingError(EXTENSION_NOT_INSTALLED);
    }
    const tracingSession =
        new ChromeTracedTracingSession(tracingSessionListener);
    await tracingSession.initConnection();

    if (!this.chromeCategories) {
      // Fetch chrome categories from the extension.
      this.chromeCategories = await tracingSession.getCategories();
      if (this.onTargetChange) {
        this.onTargetChange();
      }
    }

    return tracingSession;
  }

  disconnect(_disconnectMessage?: string): Promise<void> {
    return Promise.resolve(undefined);
  }
}
