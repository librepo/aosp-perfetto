/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include <getopt.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <atomic>
#include <iterator>
#include <thread>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"

namespace {

std::atomic<bool> done;
std::atomic<uint64_t> allocs{0};

void Thread() {
  while (!done.load(std::memory_order_relaxed)) {
    // This volatile is needed to prevent the compiler from trying to be
    // helpful and compiling a "useless" malloc + free into a noop.
    volatile char* x = static_cast<char*>(malloc(10));
    if (x) {
      x[0] = 'x';
      free(const_cast<char*>(x));
    }
    allocs.fetch_add(1, std::memory_order_relaxed);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    PERFETTO_FATAL("%s NUMBER_THREADS RUNTIME_MS", argv[0]);
  }

  char* endptr;
  long long int no_threads = strtoll(argv[1], &endptr, 10);
  if (*endptr) {
    PERFETTO_FATAL("Invalid number of threads: %s", argv[1]);
  }
  PERFETTO_CHECK(no_threads > 0);

  long long int runtime_ms = strtoll(argv[2], &endptr, 10);
  if (*endptr) {
    PERFETTO_FATAL("Invalid runtime: %s", argv[2]);
  }
  PERFETTO_CHECK(runtime_ms > 0);

  perfetto::base::TimeMillis end =
      perfetto::base::GetWallTimeMs() + perfetto::base::TimeMillis(runtime_ms);
  std::vector<std::thread> threads;
  for (size_t i = 0; i < static_cast<size_t>(no_threads); ++i)
    threads.emplace_back(Thread);

  perfetto::base::TimeMillis current = perfetto::base::GetWallTimeMs();
  while (current < end) {
    usleep(useconds_t((end - current).count()) * 1000);
    current = perfetto::base::GetWallTimeMs();
  }

  done.store(true, std::memory_order_relaxed);
  printf("%" PRIu64 "\n", allocs.load(std::memory_order_relaxed));

  for (std::thread& th : threads)
    th.join();
  return 0;
}
