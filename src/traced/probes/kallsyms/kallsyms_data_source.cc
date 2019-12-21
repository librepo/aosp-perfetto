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

#include "src/traced/probes/kallsyms/kallsyms_data_source.h"

#include <inttypes.h>
#include <stdlib.h>

#include <algorithm>
#include <utility>

#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/metatrace.h"
#include "perfetto/ext/base/scoped_file.h"
#include "src/traced/probes/kallsyms/kallsyms.h"
#include "perfetto/ext/tracing/core/trace_writer.h"

// #include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

namespace {
Kallsyms* g_sym_table;
}

// static
constexpr int KallsymsDataSource::kTypeId;

KallsymsDataSource::KallsymsDataSource(TracingSessionID session_id,
                                       std::unique_ptr<TraceWriter> writer,
                                       const DataSourceConfig&)
    : ProbesDataSource(session_id, kTypeId), writer_(std::move(writer)) {}

KallsymsDataSource::~KallsymsDataSource() = default;

void KallsymsDataSource::Start() {
  if (!g_sym_table) {
    PERFETTO_METATRACE_SCOPED(TAG_FTRACE, KALLSYMS_LOAD);
    g_sym_table = new Kallsyms();
    g_sym_table->Parse("/proc/kallsyms");
  }
}

void KallsymsDataSource::Flush(FlushRequestID, std::function<void()> callback) {
  writer_->Flush(callback);
}

void KallsymsDataSource::OnKernelAddrs(const base::FlatSet<uint64_t>& addrs) {
  PERFETTO_METATRACE_SCOPED(TAG_FTRACE, KALLSYMS_LOOKUP);
  if (!g_sym_table)
    return;
  // auto packet = writer_->NewTracePacket();
  for (uint64_t addr : addrs) {
    std::string sym_name = g_sym_table->Lookup(addr);
    PERFETTO_LOG("%" PRIx64 " -> |%s|", addr, sym_name.c_str());
    if (sym_name.empty())
      continue;
  }
}

}  // namespace perfetto
