/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/tables/macros.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

#define PERFETTO_TP_TEST_PARENT_DEFN(ctx, C) \
  PERFETTO_TP_ROOT_TABLE(ctx, ParentTable)   \
  C(int64_t, a)                              \
  C(int64_t, b)
PERFETTO_TP_TABLE(PERFETTO_TP_TEST_PARENT_DEFN);

#define PERFETTO_TP_TEST_CHILD_DEFN(ctx, C)                                \
  PERFETTO_TP_DERIVED_TABLE(ctx, ChildTable, PERFETTO_TP_TEST_PARENT_DEFN) \
  C(int64_t, c)
PERFETTO_TP_TABLE(PERFETTO_TP_TEST_CHILD_DEFN);

TEST(TableMacrosUnittest, InsertParent) {
  ParentTable parent(nullptr);
  uint32_t id = parent.Insert(123, 456);
  ASSERT_EQ(id, 0u);
  ASSERT_EQ(parent.a().Get(0), 123);
  ASSERT_EQ(parent.b().Get(0), 456);
}

TEST(TableMacrosUnittest, InsertChild) {
  ParentTable parent(nullptr);
  parent.Insert(123, 456);

  ChildTable child(&parent);
  uint32_t id = child.Insert(111, 222, 333);

  ASSERT_EQ(id, 1u);
  ASSERT_EQ(child.a().Get(0), 111);
  ASSERT_EQ(child.b().Get(0), 222);
  ASSERT_EQ(child.c().Get(0), 333);

  ASSERT_EQ(parent.a().Get(1), 111);
  ASSERT_EQ(parent.b().Get(1), 222);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
