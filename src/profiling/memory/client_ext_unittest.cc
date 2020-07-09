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

#include "perfetto/profiling/memory/client_ext.h"

#include "perfetto/ext/base/utils.h"
#include "src/profiling/memory/client.h"
#include "src/profiling/memory/client_ext_factory.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace profiling {

std::shared_ptr<Client> ConstructClient(
    UnhookedAllocator<perfetto::profiling::Client>) {
  // TODO(fmayer): Allow to set from tests.
  return {};
}

namespace {

HeapprofdHeapInfo info{"foo", nullptr};
uint32_t foo_heap_id = heapprofd_register_heap(&info, sizeof(info));

TEST(ClientExtTest, NoSession) {
  EXPECT_FALSE(heapprofd_report_allocation(foo_heap_id, 1u, 1u));
  heapprofd_report_free(foo_heap_id, 1u);
}

TEST(ClientExtTest, InitNoClient) {
  EXPECT_FALSE(heapprofd_init_session(malloc, free));
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
