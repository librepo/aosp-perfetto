/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_BASE_TEST_STATUS_MATCHERS_H_
#define SRC_BASE_TEST_STATUS_MATCHERS_H_

#include <ostream>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::base {
namespace gtest_matchers {
namespace internal_status {

inline const base::Status& GetStatus(const base::Status& status) {
  return status;
}

template <typename T>
inline const base::Status& GetStatus(const base::StatusOr<T>& status) {
  return status.status();
}

// Monomorphic implementation of matcher IsOk() for a given type T.
// T can be Status, StatusOr<>, or a reference to either of them.
template <typename T>
class MonoIsOkMatcherImpl : public testing::MatcherInterface<T> {
 public:
  void DescribeTo(std::ostream* os) const override { *os << "is OK"; }
  void DescribeNegationTo(std::ostream* os) const override {
    *os << "is not OK";
  }
  bool MatchAndExplain(T actual_value,
                       testing::MatchResultListener*) const override {
    return GetStatus(actual_value).ok();
  }
};

// Implements IsOk() as a polymorphic matcher.
class IsOkMatcher {
 public:
  template <typename T>
  operator testing::Matcher<T>() const {  // NOLINT
    return testing::Matcher<T>(new MonoIsOkMatcherImpl<const T&>());
  }
};

// Monomorphic implementation of matcher IsError() for a given type T.
// T can be Status, StatusOr<>, or a reference to either of them.
template <typename T>
class MonoIsErrorMatcherImpl : public testing::MatcherInterface<T> {
 public:
  void DescribeTo(std::ostream* os) const override { *os << "is error"; }
  void DescribeNegationTo(std::ostream* os) const override {
    *os << "is not error";
  }
  bool MatchAndExplain(T actual_value,
                       testing::MatchResultListener*) const override {
    return !GetStatus(actual_value).ok();
  }
};

// Implements IsError() as a polymorphic matcher.
class IsErrorMatcher {
 public:
  template <typename T>
  operator testing::Matcher<T>() const {  // NOLINT
    return testing::Matcher<T>(new MonoIsErrorMatcherImpl<const T&>());
  }
};

}  // namespace internal_status

// Returns a gMock matcher that matches a Status or StatusOr<> which is OK.
inline internal_status::IsOkMatcher IsOk() {
  return {};
}

// Returns a gMock matcher that matches a Status or StatusOr<> which is an
// error.
inline internal_status::IsErrorMatcher IsError() {
  return {};
}

// Macros for testing the results of functions that return absl::Status or
// absl::StatusOr<T> (for any type T).
#define EXPECT_OK(expression) \
  EXPECT_THAT(expression, ::perfetto::base::gtest_matchers::IsOk())
#define ASSERT_OK(expression) \
  ASSERT_THAT(expression, ::perfetto::base::gtest_matchers::IsOk())

}  // namespace gtest_matchers

// Add a |PrintTo| function to allow easily determining what the cause of the
// failure is.
inline void PrintTo(const Status& status, std::ostream* os) {
  *os << "Status(ok=" << status.ok() << ", message=" << status.message() << ")";
}

}  // namespace perfetto::base

#endif  // SRC_BASE_TEST_STATUS_MATCHERS_H_
