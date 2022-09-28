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

import {assertExists} from '../../base/logging';
import {
  DEFAULT_ADB_WEBSOCKET_URL,
  DEFAULT_TRACED_WEBSOCKET_URL,
} from '../../frontend/recording/recording_ui_utils';

import {RecordingError} from './recording_error_handling';
import {RecordingTargetV2} from './recording_interfaces_v2';
import {
  ANDROID_WEBSOCKET_TARGET_FACTORY,
  AndroidWebsocketTargetFactory,
} from './target_factories/android_websocket_target_factory';
import {
  HOST_OS_TARGET_FACTORY,
  HostOsTargetFactory,
} from './target_factories/host_os_target_factory';
import {targetFactoryRegistry} from './target_factory_registry';

// Depending on user selection, multiple websocket factories can be displayed,
// with default or custom URLs. This controller maintains consistency for the
// factory information.
export class WebsocketMenuController {
  private factoryKind: string = ANDROID_WEBSOCKET_TARGET_FACTORY;
  private factoryToPath = new Map<string, string>([
    [ANDROID_WEBSOCKET_TARGET_FACTORY, DEFAULT_ADB_WEBSOCKET_URL],
    [HOST_OS_TARGET_FACTORY, DEFAULT_TRACED_WEBSOCKET_URL],
  ]);

  setFactoryKind(factoryKind: string): void {
    this.factoryKind = factoryKind;
  }

  getFactoryKind(): string {
    return this.factoryKind;
  }

  getPath(): string {
    // We know that the factory kind has been set to a key that is present in
    // 'factoryToPath'.
    return assertExists(this.factoryToPath.get(this.factoryKind));
  }

  setPath(value: string): void {
    this.factoryToPath.set(this.factoryKind, value);
  }

  listTargets(): RecordingTargetV2[] {
    return this.getTargetFactory().listTargets();
  }

  onPathChange(): void {
    return this.getTargetFactory().tryEstablishWebsocket(this.getPath());
  }

  private getTargetFactory(): AndroidWebsocketTargetFactory
      |HostOsTargetFactory {
    if (this.factoryKind === ANDROID_WEBSOCKET_TARGET_FACTORY) {
      return (
          targetFactoryRegistry.get(this.factoryKind) as
          AndroidWebsocketTargetFactory);
    } else if (this.factoryKind === HOST_OS_TARGET_FACTORY) {
      return (
          targetFactoryRegistry.get(this.factoryKind) as HostOsTargetFactory);
    } else {
      throw new RecordingError(
          'Trying to connect to unknown websocket factory.');
    }
  }
}
