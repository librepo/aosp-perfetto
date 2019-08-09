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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_

#include "perfetto/tracing/data_source.h"

namespace perfetto {

namespace internal {

// TODO: Move this elsewhere.
class TrackEventDataSource : public DataSource<TrackEventDataSource> {
 public:
  void OnSetup(const SetupArgs&) override;
  void OnStart(const StartArgs&) override;
  void OnStop(const StopArgs&) override;
};

}  // namespace internal

class TrackEvent {
 public:
  static void Register();

  // TODO: String piece?
  // TODO: Templatize.
  static inline void Begin(const char* category, const char* name) {
    TraceImpl(category, name, 'B');
  }

  static inline void End(const char* category, const char* name) {
    TraceImpl(category, name, 'E');
  }

  static void FlushForTesting() { TraceImpl("", "", 'M'); }

 private:
  inline static void TraceImpl(const char* category,
                               const char* name,
                               char phase) {
    internal::TrackEventDataSource::Trace(
        [&](internal::TrackEventDataSource::TraceContext ctx) {
          WriteEvent(std::move(ctx), category, name, phase);
        });
  }

  // Outlined to reduce binary size.
  static void WriteEvent(internal::TrackEventDataSource::TraceContext ctx,
                         const char* category,
                         const char* name,
                         char phase);
};

}  // namespace perfetto

PERFETTO_DECLARE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource);

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
