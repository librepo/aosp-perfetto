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

#include "src/tools/dummyperf/session.h"

#include <cinttypes>
#include <linux/perf_event.h>
#include <sys/uio.h>
#include <unistd.h>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/pipe.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/utils.h"
#include "src/tools/dummyperf/mmap.h"
#include "src/tools/dummyperf/perf_event_fd.h"
#include "src/tools/dummyperf/pmu.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::perf {
namespace {

// base::StatusOr<perf_event_attr> ConfigurePmu(
//     const std::map<std::string, perfetto::perf::Pmu>& pmus,
//     uint32_t cpu) {
//   auto it = pmus.find("armv8_pmuv3");
//   if (it == pmus.end()) {
//     return base::ErrStatus("No pmu event found");
//   }

//   if (!it->second.cpu_mask.count(cpu)) {
//     return base::ErrStatus("No pmu support on cpu %" PRIu32, cpu);
//   }

//   perf_event_attr attr;
//   memset(&attr, 0, sizeof(perf_event_attr));
//   attr.type = it->second.type;
//   attr.size = sizeof(perf_event_attr);
//   attr.sample_period = 100000;
//   attr.freq = 0;
//   attr.wakeup_watermark = 1024 * 1024;
//   attr.disabled = 1;
//   RETURN_IF_ERROR(it->second.SetConfig({{"event", 8}}, attr));

//   return attr;
// }

base::StatusOr<perf_event_attr> ConfigureSpe(
    const std::map<std::string, perfetto::perf::Pmu>& pmus,
    uint32_t cpu) {
  auto it = pmus.find("arm_spe_0");
  if (it == pmus.end()) {
    return base::ErrStatus("No spe event found");
  }

  if (!it->second.cpu_mask.count(cpu)) {
    return base::ErrStatus("No spe support on cpu %" PRIu32, cpu);
  }

  perf_event_attr attr;
  memset(&attr, 0, sizeof(perf_event_attr));
  attr.type = it->second.type;
  attr.size = sizeof(perf_event_attr);
  attr.sample_period = 1;
  attr.sample_type = PERF_SAMPLE_TID | PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER;
  attr.sample_id_all = true;
  attr.freq = 0;
  attr.watermark = 1;
  attr.wakeup_watermark = 32 * 1024 * 1024;
  attr.aux_watermark = 128 * 1024 * 1024;
  attr.disabled = 1;
  attr.mmap = 1;
  attr.mmap2 = 1;
  attr.build_id = 1;
  attr.use_clockid = 1;
  attr.clockid = CLOCK_MONOTONIC;
  RETURN_IF_ERROR(it->second.SetConfig({{"branch_filter", 1},
                                        {"load_filter", 1},
                                        {"store_filter", 1},
                                        {"ts_enable", 1},
                                        {"pa_enable", 1},
                                        {"pct_enable", 1},
                                        {"jitter", 1}},
                                       attr));

  return attr;
}

}  // namespace

base::Status Session::CollectSpe(uint32_t tid,
                                 uint32_t cpu,
                                 base::ScopedFile out_fd,
                                 base::ScopedFile raw_fd) {
  ASSIGN_OR_RETURN(auto pmus, CollectPmu(perfetto::perf::kDevicesPath));
  ASSIGN_OR_RETURN(perf_event_attr attr, ConfigureSpe(pmus, cpu));
  ASSIGN_OR_RETURN(auto event, perfetto::perf::PerfEventFd::PerfEventOpen(
                                   attr, static_cast<int>(tid),
                                   static_cast<int>(cpu), nullptr));
  RETURN_IF_ERROR(event->CreateRingBuffer(16ull * 1024));
  RETURN_IF_ERROR(event->CreateAuxBuffer(256ull * 1024 * 1024));

  struct AuxtraceInfo {
    perf_event_header header{70, 0, sizeof(AuxtraceInfo)};
    uint32_t type = PERF_AUXTRACE_ARM_SPE;
    uint32_t reserved = 0;
    uint64_t event_type = 0;
    uint64_t a = 0;
    uint64_t b = 0;
  } info;

  info.event_type = attr.type;

  Session session(std::move(event), std::move(out_fd), std::move(raw_fd),
                  std::string(reinterpret_cast<char*>(&info), sizeof(info)));
  return session.Run();
}

void Session::Ping(base::UnixTaskRunner& tr) {
  // event_fd_->Disable();
  // event_fd_->Enable();
  tr.PostDelayedTask([&]() { this->Ping(tr); }, 1000);
}

base::Status Session::Run() {
  RETURN_IF_ERROR(WriteHeader());
  base::UnixTaskRunner task_runner;
  base::Pipe exit_pipe = base::Pipe::Create();

  task_runner.AddFileDescriptorWatch(event_fd_->fd(),
                                     [&]() { this->OnEvent(); });

  task_runner.AddFileDescriptorWatch(exit_pipe.rd.get(),
                                     [&]() { task_runner.Quit(); });

  Ping(task_runner);

  static int quit_fd = exit_pipe.wr.get();
  PERFETTO_CHECK(quit_fd == exit_pipe.wr.get());

  if (signal(SIGTERM, [](int) {
        char b = 0;
        write(quit_fd, &b, 1);
      }) == SIG_ERR) {
    return base::ErrnoStatus("signal");
  }
  if (signal(SIGINT, [](int) {
        char b = 0;
        write(quit_fd, &b, 1);
      }) == SIG_ERR) {
    return base::ErrnoStatus("signal");
  }
  if (signal(SIGHUP, [](int) {
        char b = 0;
        write(quit_fd, &b, 1);
      }) == SIG_ERR) {
    return base::ErrnoStatus("signal");
  }
  if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
    return base::ErrnoStatus("signal");
  }

  event_fd_->Enable();
  task_runner.Run();
  event_fd_->Disable();
  ReadData();
  return UpdateHeader();
}

void Session::OnEvent() {
  ReadData();
}

size_t Session::ReadData() {
  struct AuxtraceRecord {
    perf_event_header header{71,  // PERF_RECORD_AUXTRACE
                             0, sizeof(AuxtraceRecord)};
    uint64_t size;
    uint64_t offset;
    uint64_t reference = 0;
    uint32_t idx = 0;
    uint32_t tid = 0;
    int32_t cpu;
    // Alignment
    uint32_t reserved;
  } auxtrace[2];
  AuxtraceRecord* auxtrace_next = auxtrace;

  size_t ring_size = 0;
  size_t aux_size = 0;
  iovec io_start[6];
  iovec* io_next = io_start;
  event_fd_->PeakRingData([&](uint64_t, std::string_view data) {
    io_next->iov_base = const_cast<char*>(data.data());
    io_next->iov_len = data.size();
    ++io_next;
    ring_size += data.size();
  });

  if (event_fd_->has_aux_buffer()) {
    event_fd_->PeakAuxData([&](uint64_t offset, std::string_view data) {
      auxtrace_next->offset = offset;
      auxtrace_next->size = data.size();
      auxtrace_next->cpu = event_fd_->cpu();
      io_next->iov_base = auxtrace_next;
      io_next->iov_len = sizeof(AuxtraceRecord);
      ++io_next;
      io_next->iov_base = const_cast<char*>(data.data());
      io_next->iov_len = data.size();
      ++io_next;
      aux_size += data.size();
      ++auxtrace_next;
    });
  }

  if (ring_size + aux_size == 0) {
    return 0;
  }
  PERFETTO_EINTR(
      writev(out_fd_.get(), io_start, static_cast<int>(io_next - io_start)));
  event_fd_->ConsumeRingData(ring_size);
  event_fd_->ConsumeAuxData(aux_size);

  return ring_size + aux_size;
}

base::Status Session::WriteHeader() {
  struct Section {
    uint64_t offset;
    uint64_t size;
  };

  struct Header {
    struct FileHeader {
      char magic[8] = {'P', 'E', 'R', 'F', 'I', 'L', 'E', '2'};
      uint64_t size = sizeof(FileHeader);
      // Size of PerfFileAttr struct and section pointing to ids.
      uint64_t attr_size = sizeof(attr_entry);
      Section attrs{offsetof(Header, attrs_data), sizeof(attrs_data)};
      Section data{sizeof(Header),0};
      Section event_types{0, 0};
      uint64_t flags = 0;
      uint64_t flags1[3] = {0, 0, 0};
    } header;
    uint64_t id = 1;
    struct attr_entry {
      perf_event_attr attr;
      Section section{offsetof(Header, id), sizeof(id)};
    } attrs_data;
  } header;

  header.attrs_data.attr = event_fd_->attr();

  PERFETTO_EINTR(write(out_fd_.get(), &header, sizeof(header)));
  data_start_offset_ = PERFETTO_EINTR(lseek(out_fd_.get(), 0, SEEK_CUR));

  ASSIGN_OR_RETURN(std::vector<uint8_t> data,
                   CollectMappings(static_cast<uint32_t>(event_fd_->pid())));

  PERFETTO_EINTR(write(out_fd_.get(), data.data(), data.size()));

  if (!aux_info_.empty()) {
    PERFETTO_EINTR(write(out_fd_.get(), aux_info_.data(), aux_info_.size()));
  }
  EmitTimeConv();
  return base::OkStatus();
}

base::Status Session::UpdateHeader() {
  int64_t end = PERFETTO_EINTR(lseek(out_fd_.get(), 0, SEEK_CUR));
  int64_t data_size = end - data_start_offset_;
  PERFETTO_EINTR(lseek(out_fd_.get(), 48, SEEK_SET));
  PERFETTO_EINTR(write(out_fd_.get(), &data_size, sizeof(data_size)));

  PERFETTO_EINTR(lseek(out_fd_.get(), 104, SEEK_SET));
  ASSIGN_OR_RETURN(uint64_t event_id, event_fd_->GetId());
  PERFETTO_EINTR(write(out_fd_.get(), &event_id, sizeof(event_id)));
  return base::OkStatus();
}

void Session::EmitTimeConv() {
  struct time_conv_record {
    perf_event_header header{79, 0, sizeof(time_conv_record)};
    uint64_t time_shift;
    uint64_t time_mult;
    uint64_t time_zero;
    uint64_t time_cycles;
    uint64_t time_mask;
    uint8_t cap_user_time_zero;
    uint8_t cap_user_time_short;
    uint8_t reserved[6];  // alignment
  } rec;

  auto tsc = event_fd_->ReadTscParams();
  if (!tsc.ok()) {
    return;
  }

  rec.time_shift = tsc->time_shift;
  rec.time_shift = tsc->time_shift;
  rec.time_mult = tsc->time_mult;
  rec.time_zero = tsc->time_zero;
  rec.time_cycles = tsc->time_cycles;
  rec.time_mask = tsc->time_mask;
  rec.cap_user_time_zero = tsc->cap_user_time_zero;
  rec.cap_user_time_short = tsc->cap_user_time_short;

  PERFETTO_EINTR(write(out_fd_.get(), &rec, sizeof(rec)));
}

}  // namespace perfetto::perf
