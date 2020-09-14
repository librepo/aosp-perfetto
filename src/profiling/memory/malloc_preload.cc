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

#include <dlfcn.h>
#include <malloc.h>
#include <unistd.h>

#include "perfetto/base/logging.h"
#include "perfetto/profiling/memory/client_ext.h"
#include "src/profiling/memory/wrap_allocators.h"

namespace {
// AHeapProfile_registerHeap is guaranteed to be safe to call from global
// constructors.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wglobal-constructors"
uint32_t g_heap_id =
    AHeapProfile_registerHeap(AHeapInfo_create("com.android.malloc"));
#pragma GCC diagnostic pop
}  // namespace

#ifdef __cplusplus
extern "C" {
#endif

#pragma GCC visibility push(default)

void* malloc(size_t size) {
  return perfetto::profiling::wrap_malloc(
      g_heap_id, decltype (&malloc)(dlsym(RTLD_NEXT, "malloc")), size);
}

void free(void* ptr) {
  return perfetto::profiling::wrap_free(
      g_heap_id, decltype (&free)(dlsym(RTLD_NEXT, "free")), ptr);
}

void* calloc(size_t nmemb, size_t size) {
  // This is fun; dlsym calls calloc to get memory. So, we end up in an
  // infinite recursion here. Use some static memory to break.
  thread_local bool in_dlsym{false};
  static char buf[4096];
  static size_t off = 0;
  if (in_dlsym) {
    size_t cur_off = off;
    off += size;
    PERFETTO_CHECK(off < sizeof(buf));
    return &buf[cur_off];
  }
  in_dlsym = true;
  static auto* fn = decltype(&calloc)(dlsym(RTLD_NEXT, "calloc"));
  in_dlsym = false;

  return perfetto::profiling::wrap_calloc(g_heap_id, fn, nmemb, size);
}

void* realloc(void* ptr, size_t size) {
  static auto* fn = decltype(&realloc)(dlsym(RTLD_NEXT, "realloc"));
  return perfetto::profiling::wrap_realloc(g_heap_id, fn, ptr, size);
}

int posix_memalign(void** memptr, size_t alignment, size_t size) {
  static auto* fn =
      decltype(&posix_memalign)(dlsym(RTLD_NEXT, "posix_memalign"));
  return perfetto::profiling::wrap_posix_memalign(g_heap_id, fn, memptr,
                                                  alignment, size);
}

void* aligned_alloc(size_t alignment, size_t size) {
  static auto* fn = decltype(&aligned_alloc)(dlsym(RTLD_NEXT, "aligned_alloc"));
  return perfetto::profiling::wrap_memalign(g_heap_id, fn, alignment, size);
}

void* memalign(size_t alignment, size_t size) {
  static auto* fn = decltype(&memalign)(dlsym(RTLD_NEXT, "memalign"));
  return perfetto::profiling::wrap_memalign(g_heap_id, fn, alignment, size);
}

void* pvalloc(size_t size) {
  static auto* fn = decltype(&pvalloc)(dlsym(RTLD_NEXT, "pvalloc"));
  return perfetto::profiling::wrap_pvalloc(g_heap_id, fn, size);
}

void* valloc(size_t size) {
  static auto* fn = decltype(&valloc)(dlsym(RTLD_NEXT, "valloc"));
  return perfetto::profiling::wrap_valloc(g_heap_id, fn, size);
}

void* reallocarray(void* ptr, size_t nmemb, size_t size) {
  return perfetto::profiling::wrap_reallocarray(
      g_heap_id, decltype (&reallocarray)(dlsym(RTLD_NEXT, "reallocarray")),
      ptr, nmemb, size);
}

#pragma GCC visibility pop

#ifdef __cplusplus
}
#endif
