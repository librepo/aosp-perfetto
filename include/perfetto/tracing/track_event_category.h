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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_

//#include "perfetto/tracing/data_source.h"

#include <atomic>

// Each compilation unit can be in exactly one trace category namespace,
// allowing the overall program to use multiple category namespaces if
// necessary. Use this macro to select the namespace for the current compilation
// unit.
#ifndef PERFETTO_CATEGORY_NAMESPACE
#define PERFETTO_CATEGORY_NAMESPACE perfetto
#endif

// Register the set of available categories by passing a list of statically
// allocated strings to this macro. To minimize the overhead of disabled trace
// points, you should place the most frequently used categories first in the
// list.
#define PERFETTO_DEFINE_CATEGORIES(...)                                       \
  namespace PERFETTO_CATEGORY_NAMESPACE {                                     \
  constexpr ::perfetto::TrackEventCategory kPerfettoCategories[] = {          \
      __VA_ARGS__};                                                           \
  constexpr size_t kPerfettoCategoryCount =                                   \
      sizeof(kPerfettoCategories) / sizeof(kPerfettoCategories[0]);           \
  extern ::perfetto::TrackEventCategoryRegistry::StateStorageUnit             \
      g_perfetto_category_state_storage                                       \
          [::perfetto::TrackEventCategoryRegistry::CategoryStorageSize(       \
              kPerfettoCategoryCount)];                                       \
  constexpr ::perfetto::TrackEventCategoryRegistry kPerfettoCategoryRegistry( \
      kPerfettoCategoryCount,                                                 \
      &kPerfettoCategories[0],                                                \
      &g_perfetto_category_state_storage[0]);                                 \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

// Allocate storage for each category by using this macro once per category
// namespace.
#define PERFETTO_DECLARE_CATEGORIES()                                   \
  namespace PERFETTO_CATEGORY_NAMESPACE {                               \
  ::perfetto::TrackEventCategoryRegistry::StateStorageUnit              \
      g_perfetto_category_state_storage                                 \
          [::perfetto::TrackEventCategoryRegistry::CategoryStorageSize( \
              kPerfettoCategoryCount)];                                 \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

// Dynamically check if |category| is enabled for tracing.
#define PERFETTO_CATEGORY_ENABLED(category)                                  \
  PERFETTO_UNLIKELY(                                                         \
      ::PERFETTO_CATEGORY_NAMESPACE::g_perfetto_category_state_storage       \
          [::perfetto::TrackEventCategoryRegistry::Validate<                 \
              ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.Find( \
                  category)>()])

namespace perfetto {

// A compile-time representation of a track event category. See
// PERFETTO_DEFINE_CATEGORIES for registering your own categories.
struct TrackEventCategory {
  constexpr TrackEventCategory(const char* n) : name(n) {}

  const char* const name;
};

// Holds all the registered categories for one category namespace. See
// PERFETTO_DEFINE_CATEGORIES for building the registry.
// FIXME: Move to .cc.
class TrackEventCategoryRegistry {
 public:
  static constexpr size_t kInvalidCategoryIndex = static_cast<size_t>(-1);
  using StateStorageType = size_t;
  using StateStorageUnit = std::atomic<StateStorageType>;

  constexpr TrackEventCategoryRegistry(size_t category_count,
                                       const TrackEventCategory* categories,
                                       StateStorageUnit* state_storage)
      : categories_(categories),
        category_count_(category_count),
        storage_instance_size_(CategoryStorageInstanceSize(category_count)),
        state_storage_(state_storage) {}

  constexpr size_t Find(const char* name, size_t index = 0) const {
    return (index == category_count_) ? kInvalidCategoryIndex
                                      : StringEq(categories_[index].name, name)
                                            ? index
                                            : Find(name, index + 1);
  }

  // A helper for validating that a category was registered at compile time.
  template <size_t CategoryIndex>
  static constexpr size_t Validate() {
    static_assert(CategoryIndex != kInvalidCategoryIndex,
                  "A track event used an unknown category. Please add it to "
                  "PERFETTO_DEFINE_CATEGORIES().");
    return CategoryIndex;
  }

  size_t category_count() const { return category_count_; }

  const TrackEventCategory* GetCategory(size_t index) const {
    PERFETTO_DCHECK(index < category_count_);
    return &categories_[index];
  }

  // Each category has one enabled/disabled per possible data source instance.
  // The bits are packed, i.e., each byte holds the state for 8 categories. To
  // improve cache locality, the bits for each instance are stored
  // consecutively, i.e., the data looks like:
  //
  //   [inst 0, cat 0] [inst 0, cat 1] ... [inst 1, cat 0] [inst 1, cat 1] ...

  // Returns the number of |StorageStateUnit| cells needed for each data source
  // instance.
  static constexpr size_t kAlignment = sizeof(StateStorageType);
  static constexpr size_t CategoryStorageInstanceSize(size_t category_count) {
    // FIXME: Use version in base.
    return (category_count / 8 + kAlignment - 1) &
           ~(kAlignment - 1) / kAlignment;
  }

  static constexpr size_t CategoryStorageSize(size_t category_count) {
    return CategoryStorageInstanceSize(category_count) *
           internal::kMaxDataSourceInstances;
  }

  static constexpr uint32_t GetTracePointFilterCondition(
      size_t category_index) {
    return category_index <
                   internal::DataSourceStaticState::kTracePointFilterBitSize
               ? (1u << category_index)
               : 0;
  }

  static constexpr bool IsTracePointMaybeEnabled(uint32_t state,
                                                 uint32_t condition) {
    return (state & condition) == condition;
  }

  static constexpr size_t kUnitSize = sizeof(StateStorageType) * 8;
  void EnableCategory(uint32_t instance_index, size_t category_index) const {
    PERFETTO_DCHECK(instance_index < internal::kMaxDataSourceInstances);
    PERFETTO_DCHECK(category_index < category_count_);
    size_t base = instance_index * storage_instance_size_;
    size_t mask = 1ul << (category_index % kUnitSize);
    state_storage_[base + category_index / kUnitSize].fetch_or(
        mask, std::memory_order_relaxed);
  }

  void DisableCategory(uint32_t instance_index, size_t category_index) const {
    PERFETTO_DCHECK(instance_index < internal::kMaxDataSourceInstances);
    PERFETTO_DCHECK(category_index < category_count_);
    size_t base = instance_index * storage_instance_size_;
    size_t mask = 1ul << (category_index % kUnitSize);
    state_storage_[base + category_index / kUnitSize].fetch_and(
        ~mask, std::memory_order_relaxed);
  }

  bool IsEnabled(uint32_t instance_index, size_t category_index) const {
    PERFETTO_DCHECK(instance_index < internal::kMaxDataSourceInstances);
    PERFETTO_DCHECK(category_index < category_count_);
    size_t base = instance_index * storage_instance_size_;
    size_t mask = 1ul << (category_index % kUnitSize);
    return state_storage_[base + category_index / kUnitSize].load(
               std::memory_order_relaxed) &
           mask;
  }

 private:
  // TODO(skyostil): Make the compile-time routines nicer with C++14.
  static constexpr bool StringEq(const char* a, const char* b) {
    return *a != *b ? false
                    : (!*a || !*b) ? (*a == *b) : StringEq(a + 1, b + 1);
  }

  const TrackEventCategory* const categories_;
  const size_t category_count_;
  const size_t storage_instance_size_;
  StateStorageUnit* const state_storage_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_H_
