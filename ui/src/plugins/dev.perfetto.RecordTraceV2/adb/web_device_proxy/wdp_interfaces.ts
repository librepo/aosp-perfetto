// Copyright (C) 2025 The Android Open Source Project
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

// The response to the /track-devices-json
export type WdpDevicesResponse =
  | {
      error: {message: string} & (
        | {
            type: 'ORIGIN_NOT_ALLOWLISTED';
            approveUrl: string;
          }
        | {
            type: string;
            approveUrl: never;
          }
      );
    }
  | {
      error: undefined;
      device: WdpResponseDevice[];
    };

export type WdpResponseDevice = {
  serialNumber: string;
} & (
  | {
      adbStatus: 'DEVICE';
      adbProps: {
        model: string;
      };
    }
  | {
      adbStatus: 'UNAUTHORIZED';
      approveUrl: string;
    }
);
