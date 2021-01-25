// Copyright (C) 2021 The Android Open Source Project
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

// This file defines the API of messages exchanged between frontend and
// {engine, controller} worker when bootstrapping.
// TODO(primiano): this could be made more stricly typed by defining the types
// of messages for each MessagePort, e.g. TypedMessagePort<EngineMessages>. That
// requires getting rid of the frontend "Remote" logic and perhaps of the whole
// controller thread.

// Frontend -> Engine postMessage().
export interface EngineWorkerMessage {
  // The port used to receive engine messages (e.g., query commands).
  enginePort: MessagePort;
}

// Frontend -> Controller postMessage format.
export interface ControllerWorkerMessage {
  // For receiving dispatch() commands.
  controllerPort: MessagePort;

  // For publishing results back to the frontend.
  frontendPort: MessagePort;

  // For controller <> Chrome extension communication.
  extensionPort: MessagePort;

  // For reporting errors back to the frontend.
  errorReportingPort: MessagePort;
}
