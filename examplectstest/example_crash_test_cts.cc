#include <unistd.h>

#include "gtest/gtest.h"

namespace {
void __attribute__((constructor(1024))) constr() {
  char msg[] = "constructor\n";
  write(0, msg, sizeof msg);

  for (;;) {
  }
}

TEST(ExampleTest, Empty) {
  char msg[] = "test\n";
  write(0, msg, sizeof msg);
}

}  // namespace
