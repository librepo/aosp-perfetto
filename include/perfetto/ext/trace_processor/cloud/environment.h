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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ENVIRONMENT_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ENVIRONMENT_H_

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/trace_processor/cloud/session.h"

#include <functional>
#include <memory>

namespace perfetto {
namespace trace_processor {
namespace cloud {

class Environment {
 public:
  class FileReader {
   public:
    class Callback {
     public:
      virtual ~Callback();

      virtual void OnFileRead(const std::string& path, std::string data) = 0;
      virtual void OnFileReaderError(base::Status) = 0;
    };

    virtual ~FileReader();

    virtual void ReadNext() = 0;
  };

  virtual ~Environment();

  virtual std::unique_ptr<FileReader> ReadFile(const std::string& path,
                                               FileReader::Callback*) = 0;
  virtual void SpawnDetachedThread(std::function<void()>) = 0;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_ENVIRONMENT_H_
