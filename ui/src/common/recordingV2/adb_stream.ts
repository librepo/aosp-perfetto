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

import {AdbConnection} from './adb_connection';
import {ByteStream} from './byte_stream';

export class AdbStream implements ByteStream {
  onData: (rawData: Uint8Array) => void;
  close: () => void;
  // need onClose for when the Adb connection was lost

  constructor(private adbConnection: AdbConnection) {
    this.onData = (_) => {};
    this.close = () => {};
  }

  write(rawData: string|Uint8Array): void {
    this.adbConnection.write(rawData);
  }
}
