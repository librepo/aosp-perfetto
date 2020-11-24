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

#ifndef SRC_ANDROID_INTERNAL_PERFETTO_ATOMS_H_
#define SRC_ANDROID_INTERNAL_PERFETTO_ATOMS_H_

namespace perfetto {

// This must match the values of the PerfettoUploadEvent enum in:
// frameworks/base/cmds/statsd/src/atoms.proto
enum class PerfettoStatsdAtom {
  kUndefined = 0,

  kTraceBegin = 1,
  kBackgroundTraceBegin = 2,
  kOnConnect = 3,
  kOnTracingDisabled = 4,
  kUploadIncidentBegin = 8,
  kUploadIncidentFailure = 10,
  kFinalizeTraceAndExit = 11,
  kTriggerBegin = 12,
  kTriggerFailure = 14,
  kOnTimeout = 16,

  kTracedEnableTracing = 37,

  kTracedEnableTracingExistingTraceSession = 18,
  kTracedEnableTracingTooLongTrace = 19,
  kTracedEnableTracingInvalidTriggerTimeout = 20,
  kTracedEnableTracingDurationWithTrigger = 21,
  kTracedEnableTracingStopTracingWriteIntoFile = 22,
  kTracedEnableTracingDuplicateTriggerName = 23,
  kTracedEnableTracingInvalidDeferredStart = 24,
  kTracedEnableTracingInvalidBufferSize = 25,
  kTracedEnableTracingBufferSizeTooLarge = 26,
  kTracedEnableTracingTooManyBuffers = 27,
  kTracedEnableTracingDuplicateSessionName = 28,
  kTracedEnableTracingSessionNameTooRecent = 29,
  kTracedEnableTracingTooManySessionsForUid = 30,
  kTracedEnableTracingTooManyConcurrentSessions = 31,
  kTracedEnableTracingInvalidFdOutputFile = 32,
  kTracedEnableTracingFailedToCreateFile = 33,
  kTracedEnableTracingOom = 34,
  kTracedStartTracingInvalidSession = 35,
  kTracedStartTracingInvalidSessionState = 36,

  kUploadIncidentSuccess = 9,

  kTriggerSuccess = 13,

  kHitGuardrails = 15,

  kNotUploadingEmptyTrace = 17,
};

}  // namespace perfetto

#endif  // SRC_ANDROID_INTERNAL_PERFETTO_ATOMS_H_
