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

#ifndef INCLUDE_PERFETTO_EXT_BASE_ATOMIC_SHARED_PTR_H_
#define INCLUDE_PERFETTO_EXT_BASE_ATOMIC_SHARED_PTR_H_

#include <atomic>
#include <memory>

// This class is a wrapper around std::atomic<std::shared_ptr<T>>.
// It exists for this reason:
// - shared_ptr<T> itself is not thread safe. The control block is (and the T
//   usually is), but the shared_ptr itself (i.e. the pointer to the control
//   block) is not.
// - When swapping instances of a shared_ptr in a multi-threaded context, one
//   has to do the following:
// - In C++17 and below: use std::shared_ptr<T>::atomic_load/store operations.
//   These however have been deprecated in C++20 and aggressively marked as
//   deprecated by the latest libcxx
// - In C++20 and above: use std::atomic<std::shared_ptr<T>> instead.
// This class just encapsulates all the #if __cplusplus shenanigans
// See https://github.com/google/perfetto/issues/785 .

namespace perfetto::base {

template <typename T>
class AtomicSharedPtr {
 public:
  inline void atomic_store(std::shared_ptr<T> p) {
#if __cplusplus >= 202002L
    ptr_.store(std::move(p));
#else
    std::atomic_store(&ptr_, std::move(p));
#endif
  }

  inline std::shared_ptr<T> atomic_load() {
#if __cplusplus >= 202002L
    return ptr_.load();
#else
    return std::atomic_load(&ptr_);
#endif
  }

  void reset() { atomic_store(std::shared_ptr<T>()); }

 private:
#if __cplusplus >= 202002L
  std::atomic<std::shared_ptr<T>> ptr_;
#else
  std::shared_ptr<T> ptr_;
#endif
};

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_EXT_BASE_ATOMIC_SHARED_PTR_H_
