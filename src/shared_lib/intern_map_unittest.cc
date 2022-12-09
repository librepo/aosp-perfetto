#include "src/shared_lib/intern_map.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

TEST(InternMapTest, SmallValue) {
  const char kSmallValue[] = "A";
  InternMap iids;

  auto res1 = iids.FindOrAssign(/*type=*/0, kSmallValue, sizeof(kSmallValue));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res1.iid, 0u);

  auto res2 = iids.FindOrAssign(/*type=*/0, kSmallValue, sizeof(kSmallValue));

  EXPECT_FALSE(res2.newly_assigned);
  EXPECT_EQ(res1.iid, res1.iid);
}

TEST(InternMapTest, BigValue) {
  const char kBigValue[] = "ABCDEFGHIJKLMNOP";
  InternMap iids;

  auto res1 = iids.FindOrAssign(/*type=*/0, kBigValue, sizeof(kBigValue));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res1.iid, 0u);

  auto res2 = iids.FindOrAssign(/*type=*/0, kBigValue, sizeof(kBigValue));

  EXPECT_FALSE(res2.newly_assigned);
  EXPECT_EQ(res1.iid, res1.iid);
}

TEST(InternMapTest, TwoValuesSameType) {
  const char kValue1[] = "A";
  const char kValue2[] = "ABCDEFGHIJKLMNOP";
  InternMap iids;

  auto res1 = iids.FindOrAssign(/*type=*/0, kValue1, sizeof(kValue1));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res1.iid, 0u);

  auto res2 = iids.FindOrAssign(/*type=*/0, kValue2, sizeof(kValue2));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res1.iid, res2.iid);
}

TEST(InternMapTest, SameValueDifferentTypes) {
  const char kValue[] = "A";
  InternMap iids;

  auto res1 = iids.FindOrAssign(/*type=*/0, kValue, sizeof(kValue));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res1.iid, 0u);

  auto res2 = iids.FindOrAssign(/*type=*/1, kValue, sizeof(kValue));

  EXPECT_TRUE(res1.newly_assigned);
  EXPECT_NE(res2.iid, 0u);
}

}  // namespace
}  // namespace perfetto
