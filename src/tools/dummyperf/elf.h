/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TOOLS_DUMMYPERF_ELF_H_
#define SRC_TOOLS_DUMMYPERF_ELF_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/address_range.h"


namespace perfetto {
namespace trace_processor {

class DsoInterface;
class TraceProcessorContext;

class Elf {
 public:
  enum class Type { kNone, kRelocatable, kExecutable, kSharedObject, kUnknown };
  static const char* ToCString(Elf::Type type);

  static base::StatusOr<std::unique_ptr<Elf>> Load(const std::string& path);
    static base::StatusOr<std::unique_ptr<Elf>> Read(const std::string& path, TraceBlobView tbv);
  virtual ~Elf();

  virtual Type GetType() = 0;
  virtual std::optional<base::StringView> GetSoName() = 0;

  virtual base::StatusOr<std::string> ReadBuildId() = 0;
  virtual base::Status GetLoadBias(uint64_t& out) = 0;
  virtual base::Status GetExecutableSegments(
      AddressRangeMap<TraceBlob>& segments) = 0;
  virtual base::Status GetSymbols(
      AddressRangeMap<base::StringView>& symbols) = 0;
  virtual base::Status GetPltEntries(
      AddressRangeMap<base::StringView>& entries) = 0;
  virtual base::FlatHashMap<base::StringView, AddressRange>
  GetExecutableSections() = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TOOLS_DUMMYPERF_ELF_H_
