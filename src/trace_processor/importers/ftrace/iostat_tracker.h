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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_IOSTAT_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_IOSTAT_TRACKER_H_

#include "perfetto/protozero/field.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class IostatTracker {
 public:
  explicit IostatTracker(TraceProcessorContext*);

  void ParseF2fsIostat(int64_t timestamp, protozero::ConstBytes blob);

 private:
  TraceProcessorContext* const context_;

  // F2FS iostat
  const StringId f2fs_iostat_app_write_id_;
  const StringId f2fs_iostat_app_direct_id_;
  const StringId f2fs_iostat_app_buffered_id_;
  const StringId f2fs_iostat_app_mapped_id_;
  const StringId f2fs_iostat_fs_data_id_;
  const StringId f2fs_iostat_fs_node_id_;
  const StringId f2fs_iostat_fs_meta_id_;
  const StringId f2fs_iostat_gc_data_id_;
  const StringId f2fs_iostat_gc_node_id_;
  const StringId f2fs_iostat_cp_data_id_;
  const StringId f2fs_iostat_cp_node_id_;
  const StringId f2fs_iostat_cp_meta_id_;
  const StringId f2fs_iostat_app_read_id_;
  const StringId f2fs_iostat_app_direct_read_id_;
  const StringId f2fs_iostat_app_buffered_read_id_;
  const StringId f2fs_iostat_app_mapped_read_id_;
  const StringId f2fs_iostat_fs_data_read_id_;
  const StringId f2fs_iostat_fs_gdata_read_id_;
  const StringId f2fs_iostat_fs_cdata_read_id_;
  const StringId f2fs_iostat_fs_node_read_id_;
  const StringId f2fs_iostat_fs_meta_read_id_;
  const StringId f2fs_iostat_fs_discard_id_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_IOSTAT_TRACKER_H_
