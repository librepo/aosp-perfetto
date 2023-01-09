/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"

#include <functional>
#include <memory>

namespace perfetto {
namespace protos {
namespace gen {

class CloudTraceProcessorSessionRequest;
class CloudTraceProcessorSessionResponse;

}  // namespace gen
}  // namespace protos
}  // namespace perfetto

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Session;
using ScopedSession = std::unique_ptr<Session, std::function<void(Session*)>>;

class Session {
 public:
  using Request = protos::gen::CloudTraceProcessorSessionRequest;
  using Response = protos::gen::CloudTraceProcessorSessionResponse;

  class Callback {
   public:
    virtual ~Callback();

    virtual void OnSessionResponse(const std::string& session_id,
                                   const Response&) = 0;
    virtual void OnSessionError(const std::string& session_id,
                                base::Status) = 0;
  };

  explicit Session(std::string session_id)
      : session_id_(std::move(session_id)) {}
  virtual ~Session();

  virtual void ProcessRequest(const Request&) = 0;

  const std::string& session_id() const { return session_id_; }

 private:
  std::string session_id_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_H_
