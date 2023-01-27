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

#ifndef INCLUDE_PERFETTO_BASE_SIMPLE_TIME_H_
#define INCLUDE_PERFETTO_BASE_SIMPLE_TIME_H_

namespace perfetto {
namespace base {

// A very simple class to replace std::chrono::* classes.
// Including <chrono> causes a significant build size increase, so when this is
// a concern, we use this simple replacement instead.
class SimpleTime {
 public:
  explicit constexpr SimpleTime(int64_t value = 0) : value_(value) {}

  int64_t count() const { return value_; }

  SimpleTime operator-(const SimpleTime& t2) const {
    return SimpleTime(value_ - t2.value_);
  }

  SimpleTime operator+(const SimpleTime& t2) const {
    return SimpleTime(value_ + t2.value_);
  }

  bool operator==(const SimpleTime& t2) const { return value_ == t2.value_; }

  bool operator<(const SimpleTime& t2) const { return value_ < t2.value_; }

  bool operator<=(const SimpleTime& t2) const { return value_ <= t2.value_; }

  bool operator>(const SimpleTime& t2) const { return value_ > t2.value_; }

  bool operator>=(const SimpleTime& t2) const { return value_ >= t2.value_; }

 private:
  int64_t value_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_BASE_SIMPLE_TIME_H_
