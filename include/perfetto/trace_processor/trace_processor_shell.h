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

#ifndef INCLUDE_PERFETTO_TRACE_PROCESSOR_TRACE_PROCESSOR_SHELL_H_
#define INCLUDE_PERFETTO_TRACE_PROCESSOR_TRACE_PROCESSOR_SHELL_H_

namespace perfetto {
namespace trace_processor {

// Runs the main(argc, argv) function of trace processor shell.
//
// This is helper function is used when embedders cannot execute shell
// but still want the functionality/API shell provides on top of trace
// processor.
//
// For example, this function is useful if an Android app wants to include shell
// as part of its apk. Since it is difficult for Android apps to execute
// binaries, they can instead embed trace procesor shell as a static library
// inside a shared library they own and use JNI to call this function.
int TraceProcessorShellMain(int argc, char** argv);

}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACE_PROCESSOR_TRACE_PROCESSOR_SHELL_H_
