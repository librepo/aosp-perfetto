/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SRC_PERFETTO_CMD_PERFETTO_ATOMS_H_
#define SRC_PERFETTO_CMD_PERFETTO_ATOMS_H_

namespace perfetto {

// This must match the values of the PerfettoUploadEvent enum in:
// frameworks/base/cmds/statsd/src/atoms.proto
enum PerfettoUploadEvent {
  kPerfettoUndefined = 0,

  kPerfettoTraceBegin = 1,
  kPerfettoBackgroundTraceBegin = 2,

  kPerfettoOnConnect = 3,
  kPerfettoOnTracingDisabled = 4,

  kPerfettoUploadDropboxBegin = 5,
  kPerfettoUploadDropboxSuccess = 6,
  kPerfettoUploadDropboxFailure = 7,

  kPerfettoUploadIncidentBegin = 8,
  kPerfettoUploadIncidentSuccess = 9,
  kPerfettoUploadIncidentFailure = 10,

  kPerfettoFinalizeTraceAndExit = 11,

  kPerfettoTriggerBegin = 12,
  kPerfettoTriggerSuccess = 13,
  kPerfettoTriggerFailure = 14,

  kPerfettoHitGuardrails = 15,
  kPerfettoOnTimeout = 16,
  kPerfettoNotUploadingEmptyTrace = 17,
};

}  // namespace perfetto

#endif  // SRC_PERFETTO_CMD_PERFETTO_ATOMS_H_
