/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_TRIVIAL_H_
#define TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_TRIVIAL_H_

#include <string>

namespace perfetto {
namespace trace_to_text {

// Return readable trace. Output can be saved in a file.
// This is a trivial implementation of trace_to_text. It does't support
// trace_to_text conversion in a stream. It loads the entire trace in memory
// and then converts to text form.
// This should be used only for small trace, mostly for trivial examples.
std::string TraceToTextTrivial(const std::string& binary_trace_content);

}  // namespace trace_to_text
}  // namespace perfetto

#endif  // TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_TRIVIAL_H_
