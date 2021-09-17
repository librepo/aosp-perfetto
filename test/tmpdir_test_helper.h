/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef TEST_TMPDIR_TEST_HELPER_H_
#define TEST_TMPDIR_TEST_HELPER_H_

#include <stack>
#include <string>

#include "perfetto/ext/base/temp_file.h"

namespace perfetto {

// Helper to construct and automatically destroy temporary file hierarchies in
// unit tests.
class TmpdirTestHelper {
 public:
  TmpdirTestHelper();
  virtual ~TmpdirTestHelper();

  // Returns the absolute path where the temporary hierarchy is located.
  const std::string& path() const { return tmp_dir_.path(); }

  // Prepends `path()` to `relative_path` (making it an absolute path).
  std::string AbsolutePath(const std::string& relative_path) const;

  // Creates a directory at `relative_path`. All the parent directories should
  // have been created. Asserts in case of failure.
  void AddDir(const std::string& relative_path);
  // Creates a file at `relative_path` which contains `content`. All the parent
  // directories should have been created. Asserts in case of failure.
  void AddFile(const std::string& relative_path, const std::string& content);

 private:
  base::TempDir tmp_dir_;
  std::stack<std::string> dirs_to_remove_;
  std::stack<std::string> files_to_remove_;
};

}  // namespace perfetto

#endif  // TEST_TMPDIR_TEST_HELPER_H_
