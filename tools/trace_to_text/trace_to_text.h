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

#ifndef TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_H_
#define TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_H_

#include <iostream>

namespace perfetto {
namespace trace_to_text {

// Returns true in case of success.
// @is_gzip - true if the input is a gunzip file. We could actually figure this
// out by reading the first 2 bytes of input stream and compare them with
// `1f 8b`, but this will have side-effect because in protobuf encoding, there
// are no such reserved header bytes, and hence these 2 bytes could mean
// something else in protobuf file.
bool TraceToText(std::istream* input, bool is_gzip, std::ostream* output);

}  // namespace trace_to_text
}  // namespace perfetto

#endif  // TOOLS_TRACE_TO_TEXT_TRACE_TO_TEXT_H_
