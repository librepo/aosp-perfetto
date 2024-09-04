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

#include "test/gtest_and_gmock.h"

#include "src/protovm/intrusive_map.h"
#include "src/protovm/node.h"

namespace perfetto {
namespace protovm {
namespace test {

class IntrusiveMapTest : public ::testing::Test {
 protected:
  void SetUp() override {}

  void TearDown() override {
    map_node_0.GetIf<IntrusiveMapNode>()->value.release();
    map_node_1.GetIf<IntrusiveMapNode>()->value.release();
    map_node_2.GetIf<IntrusiveMapNode>()->value.release();
    map_node_3.GetIf<IntrusiveMapNode>()->value.release();
  }

  void CheckEqual(IntrusiveMap& map,
                  const std::vector<Node*>& expected_map_nodes) const {
    ASSERT_EQ(map.Size(), expected_map_nodes.size());

    auto it_actual = map.Iterate();
    auto it_expected = expected_map_nodes.cbegin();

    for (size_t i = 0; i < expected_map_nodes.size(); ++i) {
      ASSERT_TRUE(it_actual);
      ASSERT_NE(it_expected, expected_map_nodes.cend());
      ASSERT_EQ(&it_actual.GetMapNode(), *it_expected);
      ++it_actual;
      ++it_expected;
    }
  }

  Node value_node_0{};
  Node value_node_1{};
  Node value_node_2{};
  Node value_node_3{};

  Node map_node_0{IntrusiveMapNode{0, UniquePtr<Node>{&value_node_0}}};
  Node map_node_1{IntrusiveMapNode{1, UniquePtr<Node>{&value_node_1}}};
  Node map_node_2{IntrusiveMapNode{2, UniquePtr<Node>{&value_node_2}}};
  Node map_node_3{IntrusiveMapNode{3, UniquePtr<Node>{&value_node_3}}};

  IntrusiveMap map_;
};

TEST_F(IntrusiveMapTest, Insert) {
  auto it = map_.Insert(map_node_3);
  ASSERT_EQ(&it.GetMapNode(), &map_node_3);
  CheckEqual(map_, {&map_node_3});

  it = map_.Insert(map_node_0);
  ASSERT_EQ(&it.GetMapNode(), &map_node_0);
  CheckEqual(map_, {&map_node_0, &map_node_3});

  it = map_.Insert(map_node_2);
  ASSERT_EQ(&it.GetMapNode(), &map_node_2);
  CheckEqual(map_, {&map_node_0, &map_node_2, &map_node_3});

  it = map_.Insert(map_node_1);
  ASSERT_EQ(&it.GetMapNode(), &map_node_1);
  CheckEqual(map_, {&map_node_0, &map_node_1, &map_node_2, &map_node_3});
}

TEST_F(IntrusiveMapTest, Remove_NodeParam) {
  map_.Insert(map_node_0);
  map_.Insert(map_node_1);
  map_.Insert(map_node_2);
  map_.Insert(map_node_3);
  CheckEqual(map_, {&map_node_0, &map_node_1, &map_node_2, &map_node_3});

  map_.Remove(map_node_0);
  CheckEqual(map_, {&map_node_1, &map_node_2, &map_node_3});

  map_.Remove(map_node_2);
  CheckEqual(map_, {&map_node_1, &map_node_3});

  map_.Remove(map_node_3);
  CheckEqual(map_, {&map_node_1});

  map_.Remove(map_node_1);
  CheckEqual(map_, {});
}

TEST_F(IntrusiveMapTest, Remove_IteratorParam) {
  map_.Insert(map_node_0);
  map_.Insert(map_node_1);
  map_.Insert(map_node_2);
  map_.Insert(map_node_3);
  CheckEqual(map_, {&map_node_0, &map_node_1, &map_node_2, &map_node_3});

  auto it = map_.Iterate();

  it = map_.Remove(it);
  ASSERT_TRUE(it);
  CheckEqual(map_, {&map_node_1, &map_node_2, &map_node_3});

  it = map_.Remove(it);
  ASSERT_TRUE(it);
  CheckEqual(map_, {&map_node_2, &map_node_3});

  it = map_.Remove(it);
  ASSERT_TRUE(it);
  CheckEqual(map_, {&map_node_3});

  it = map_.Remove(it);
  ASSERT_FALSE(it);
  CheckEqual(map_, {});
}

TEST_F(IntrusiveMapTest, Find) {
  // Empty
  auto it = map_.Find(1);
  ASSERT_FALSE(it);

  // No match
  map_.Insert(map_node_2);
  it = map_.Find(1);
  ASSERT_FALSE(it);

  // Match (size = 1)
  it = map_.Find(2);
  ASSERT_TRUE(it);
  ASSERT_EQ(&it.GetMapNode(), &map_node_2);

  // Match (size = 2)
  map_.Insert(map_node_0);
  ASSERT_TRUE(map_.Find(2));
  ASSERT_TRUE(map_.Find(0));
}

TEST_F(IntrusiveMapTest, FindLowerOrEqual) {
  // Empty
  auto it = map_.FindLastLowerOrEqual(10);
  ASSERT_FALSE(it);

  // No Match
  map_.Insert(map_node_1);
  map_.Insert(map_node_3);
  it = map_.FindLastLowerOrEqual(0);
  ASSERT_FALSE(it);

  // Match equal
  it = map_.FindLastLowerOrEqual(3);
  ASSERT_TRUE(it);
  ASSERT_EQ(&it.GetMapNode(), &map_node_3);

  // Match lower
  it = map_.FindLastLowerOrEqual(2);
  ASSERT_TRUE(it);
  ASSERT_EQ(&it.GetMapNode(), &map_node_1);

  // Match lower
  it = map_.FindLastLowerOrEqual(4);
  ASSERT_TRUE(it);
  ASSERT_EQ(&it.GetMapNode(), &map_node_3);
}

TEST_F(IntrusiveMapTest, Size) {
  ASSERT_EQ(map_.Size(), static_cast<size_t>(0));

  map_.Insert(map_node_0);
  ASSERT_EQ(map_.Size(), static_cast<size_t>(1));

  map_.Insert(map_node_1);
  ASSERT_EQ(map_.Size(), static_cast<size_t>(2));

  map_.Remove(map_node_0);
  ASSERT_EQ(map_.Size(), static_cast<size_t>(1));

  map_.Remove(map_node_1);
  ASSERT_EQ(map_.Size(), static_cast<size_t>(0));
}

}  // namespace test
}  // namespace protovm
}  // namespace perfetto
