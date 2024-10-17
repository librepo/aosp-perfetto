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
#include "third_party/bsd_tree/tree.h"

namespace perfetto {
namespace base {
namespace {

struct Person {
  std::string name;
  int age;
  RB_ENTRY(Person) tree_node{};
};

RB_HEAD(PersonTree, Person);

int PersonCmp(Person* a, Person* b) {
  return strcmp(a->name.c_str(), b->name.c_str());
}

RB_GENERATE_STATIC(PersonTree, Person, tree_node, PersonCmp)

std::string StringifyTree(PersonTree& tree) {
  Person* p;
  std::string tree_str;
  RB_FOREACH(p, PersonTree, &tree) {
    tree_str += p->name + ":" + std::to_string(p->age) + "\n";
  }
  return tree_str;
}

TEST(IntrusiveTreeTest, RB) {
  PersonTree tree{};

  auto p1 = std::make_unique<Person>(Person{"aaa", 10});
  auto p2 = std::make_unique<Person>(Person{"bbb", 20});
  auto p3 = std::make_unique<Person>(Person{"ccc", 30});

  RB_INSERT(PersonTree, &tree, p3.get());
  RB_INSERT(PersonTree, &tree, p1.get());
  RB_INSERT(PersonTree, &tree, p2.get());

  EXPECT_EQ(StringifyTree(tree), "aaa:10\nbbb:20\nccc:30\n");

  {
    Person find{"ccc", 0};
    Person* it = RB_FIND(PersonTree, &tree, &find);
    ASSERT_NE(it, nullptr);
    ASSERT_EQ(it->age, 30);
  }

  {
    Person find{"not found", 0};
    Person* it = RB_FIND(PersonTree, &tree, &find);
    ASSERT_EQ(it, nullptr);
  }

  RB_REMOVE(PersonTree, &tree, p2.get());
  p2.reset();
  EXPECT_EQ(StringifyTree(tree), "aaa:10\nccc:30\n");

  RB_REMOVE(PersonTree, &tree, p1.get());
  p2.reset();
  EXPECT_EQ(StringifyTree(tree), "ccc:30\n");

  {
    Person find{"bbb", 0};
    Person* it = RB_FIND(PersonTree, &tree, &find);
    ASSERT_EQ(it, nullptr);
  }
}

}  // namespace
}  // namespace base
}  // namespace perfetto
