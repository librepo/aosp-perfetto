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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_REGISTRY_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_REGISTRY_H_

#include "perfetto/tracing/internal/track_event_data_source.h"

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
//
// Example:
//
//   In my_tracing.h:
//
//       PERFETTO_DEFINE_CATEGORIES("base", "v8", "cc");
//
//   In my_tracing.cc:
//
//       #include "my_tracing.h"
//       PERFETTO_DECLARE_CATEGORIES();
//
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

// At compile time, turns a category name represented by a static string into an
// index into the current category registry. An build error will be generated if
// the category hasn't been registered. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_CATEGORY_INDEX(category)                            \
  ::perfetto::TrackEventCategoryRegistry::Validate<                  \
      ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.Find( \
          category)>()

namespace perfetto {

// A compile-time representation of a track event category. See
// PERFETTO_DEFINE_CATEGORIES for registering your own categories.
class TrackEventCategory {
 public:
  constexpr TrackEventCategory(const char* n) : name(n) {}

  const char* const name;
};

// Holds all the registered categories for one category namespace. See
// PERFETTO_DEFINE_CATEGORIES for building the registry.
class TrackEventCategoryRegistry {
 public:
  using StateStorageType = size_t;
  using StateStorageUnit = std::atomic<StateStorageType>;

  constexpr TrackEventCategoryRegistry(size_t category_count,
                                       const TrackEventCategory* categories,
                                       StateStorageUnit* state_storage)
      : categories_(categories),
        category_count_(category_count),
        storage_instance_size_(CategoryStorageInstanceSize(category_count)),
        state_storage_(state_storage) {}

  size_t category_count() const { return category_count_; }

  // Returns a category based on its index.
  const TrackEventCategory* GetCategory(size_t index) const;

  // Turn tracing on or off for the given category in a track event data source
  // instance.
  void EnableCategory(uint32_t instance_index, size_t category_index) const;
  void DisableCategory(uint32_t instance_index, size_t category_index) const;

  // --------------------------------------------------------------------------
  // Category state storage
  // --------------------------------------------------------------------------
  //
  // (The following methods are used for the category registration macro and
  // typically don't need to be called by other code.)
  //
  // Each category has one enabled/disabled per possible data source instance.
  // The bits are packed, i.e., each byte holds the state for 8 categories. To
  // improve cache locality, the bits for each instance are stored
  // consecutively, i.e., the data looks like:
  //
  //   (inst0, cat0) (inst0, cat1) ... (inst1, cat0) (inst1, cat1) ...

  // Returns the number of |StorageStateUnit| cells needed for each data source
  // instance.
  static constexpr size_t kAlignment = sizeof(StateStorageType);
  static constexpr size_t CategoryStorageInstanceSize(size_t category_count) {
    return (category_count / 8 + kAlignment - 1) &
           ~(kAlignment - 1) / kAlignment;
  }

  static constexpr size_t CategoryStorageSize(size_t category_count) {
    return CategoryStorageInstanceSize(category_count) *
           internal::kMaxDataSourceInstances;
  }

  // --------------------------------------------------------------------------
  // Trace point support
  // --------------------------------------------------------------------------
  //
  // (The following methods are used by the track event trace point
  // implementation and typically don't need to be called by other code.)

  // At compile time, turn a category name into an index into the registry.
  // Returns kInvalidCategoryIndex if the category was not found.
  static constexpr size_t kInvalidCategoryIndex = static_cast<size_t>(-1);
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

  // A fast path for checking if a category is enabled or not based on the
  // (process-wide) trace point filter state. This can return a false positive
  // if the trace category is beyond the range that is reserved for fast lookup.
  template <size_t category_index>
  static constexpr bool IsTracePointMaybeEnabled(uint32_t state) {
    return (state & GetTracePointFilterCondition(category_index)) ==
           GetTracePointFilterCondition(category_index);
  }

  // Compute the trace point filter bit which is set if tracing is enabled for
  // |category_index| or 0 if the index is too high.
  static constexpr uint32_t GetTracePointFilterCondition(
      size_t category_index) {
    return category_index <
                   internal::DataSourceStaticState::kTracePointFilterBitSize
               ? (1u << category_index)
               : 0;
  }

  // Check if tracing of a category is enabled for a given track event data
  // source instance.
  bool IsCategoryEnabled(uint32_t instance_index, size_t category_index) const {
    return WithCategoryState<bool>(
        instance_index, category_index,
        [](StateStorageUnit* state, size_t mask) {
          return state->load(std::memory_order_relaxed) & mask;
        });
  }

 private:
  template <typename Result = void, typename Callback>
  Result WithCategoryState(size_t instance_index,
                           size_t category_index,
                           Callback callback) const {
    PERFETTO_DCHECK(instance_index < internal::kMaxDataSourceInstances);
    PERFETTO_DCHECK(category_index < category_count_);
    constexpr size_t kUnitSize = sizeof(StateStorageType) * 8;
    size_t base = instance_index * storage_instance_size_;
    size_t mask = 1ul << (category_index % kUnitSize);
    return callback(&state_storage_[base + category_index / kUnitSize], mask);
  }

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

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_REGISTRY_H_
