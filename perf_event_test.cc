#include "perfetto/base/logging.h"

#include <inttypes.h>
#include <linux/perf_event.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <unistd.h>
#include <string>

namespace {

int perf_event_open(perf_event_attr* attr,
                    pid_t pid,
                    int cpu,
                    int group_fd,
                    unsigned long flags) {
  return static_cast<int>(
      syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags));
}

const size_t map_sz = 4096 * 129;
int g_fds[256]{};
char* g_mmaps[256]{};

void BeginReadCpu(int cpu) {
  struct perf_event_attr pe;
  memset(&pe, 0, sizeof(perf_event_attr));
  pe.size = sizeof(perf_event_attr);
  pe.exclude_kernel = true;
  pe.disabled = false;

  // Ask the kernel to tune sampling period to get ~100 Hz.
  pe.type = PERF_TYPE_HARDWARE;
  pe.config = PERF_COUNT_HW_CPU_CYCLES;
  pe.sample_freq = 1000;
  pe.freq = true;

  pe.sample_type = PERF_SAMPLE_TID | PERF_SAMPLE_STACK_USER;
  // Needs to be < ((u16)(~0u)), and have bottom 8 bits clear.
  pe.sample_stack_user = (1u << 13);

  // Note: can't use inherit with task-scoped event mmap
  pe.inherit = false;

  int& fd = g_fds[cpu];
  fd = perf_event_open(&pe, /*pid*/ -1, /*cpu=*/cpu, /*group_fd=*/-1,
                       /*flags=*/0);
  PERFETTO_CHECK(fd > 0);

  g_mmaps[cpu] = static_cast<char*>(
      mmap(nullptr, map_sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));

  PERFETTO_CHECK(g_mmaps[cpu] != MAP_FAILED);
}

void EndReadCpu(int cpu) {
  char* mmap_addr = g_mmaps[cpu];

  auto* meta = reinterpret_cast<volatile perf_event_mmap_page*>(mmap_addr);
  PERFETTO_CHECK(meta->data_offset == 4096);
  PERFETTO_CHECK(meta->data_size = map_sz - 4096);

  if (meta->data_head == 0) {
    PERFETTO_ELOG("no samples on cpu %d", cpu);
    return;
  }

  char* mmap_buf = reinterpret_cast<char*>(mmap_addr) + 4096;
  size_t buf_len = meta->data_size;

  // read & print the samples so far (without consumption)
  size_t data_head = meta->data_head;
  for (char* rd = mmap_buf; rd < mmap_buf + (data_head % buf_len);) {
    auto* evt_header = reinterpret_cast<struct perf_event_header*>(rd);
    if (evt_header->type == PERF_RECORD_SAMPLE) {
      // tid & pid of the sample
      char* eptr = rd + sizeof(struct perf_event_header);
      PERFETTO_ILOG("pid: %u, tid: %u", *reinterpret_cast<uint32_t*>(eptr),
                    *reinterpret_cast<uint32_t*>(eptr + 4));
      eptr += 4 + 4;

      // stack sample
      uint64_t sz = *reinterpret_cast<uint64_t*>(eptr);
      eptr += 8;
      char* stack_start = eptr;

      // skip the raw stack data
      eptr += sz;

      uint64_t dyn_sz = 0;
      if (sz > 0) {
        dyn_sz = *reinterpret_cast<uint64_t*>(eptr);
        eptr += 8;
        PERFETTO_LOG("stack size max:[%" PRIu64 "] actual:[%" PRIu64 "]", sz,
                     dyn_sz);
      }

      std::string stringbuf;
      for (char* p = stack_start; p < stack_start + dyn_sz; ++p) {
        stringbuf += isalnum(*p) ? *p : '.';
      }
      PERFETTO_LOG("Buf: %s", stringbuf.c_str());

      PERFETTO_CHECK(eptr == rd + evt_header->size);
    }  // if PERF_RECORD_SAMPLE

    rd += evt_header->size;
  }
}

}  // namespace

int main() {
  const int cpus = static_cast<int>(sysconf(_SC_NPROCESSORS_CONF));
  for (int cpu = 0; cpu < cpus; cpu++)
    BeginReadCpu(cpu);

  sleep(1);

  for (int cpu = 0; cpu < cpus; cpu++)
    EndReadCpu(cpu);
}
