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

#include "src/trace_processor/util/zip_reader.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace util {
namespace {

TEST(ZipReaderTest, AAA) {
  ZipReader zr;
  std::string f;
  base::ReadFile("/Users/primiano/Downloads/bugreport.zip", &f);

  for (size_t x = 0; x < f.size();) {
    size_t len = std::min(size_t(random() % 1024), f.size() - x);
    zr.Push(&f[x], len);
    x += len;
  }
  // zr.Push(f.data(), f.size());

  for (const auto& fl : zr.files()) {
    PERFETTO_LOG("%s", fl.name().c_str());
    auto vec = fl.Decompress();
    if (!base::EndsWith(fl.name(), ".txt"))
      continue;
    // fl.DecompressLines([] (std::vector<base::StringView> lines) {
    //   for (base::StringView line : lines) {
    //     PERFETTO_LOG("%s", line.ToStdString().c_str());
    //   }
    // });
    // std::string str(reinterpret_cast<const char*>(vec.data()), vec.size());
    // PERFETTO_LOG("%s", str.c_str());
  }
}

}  // namespace
}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto
