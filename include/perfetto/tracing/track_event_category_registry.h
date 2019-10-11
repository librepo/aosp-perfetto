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

#include "perfetto/tracing/data_source.h"

#include <atomic>

// Each compilation unit can be in exactly one trace category namespace,
// allowing the overall program to use multiple category namespaces if
// necessary. Use this macro to select the namespace for the current compilation
// unit.
#ifndef PERFETTO_CATEGORY_NAMESPACE
#define PERFETTO_CATEGORY_NAMESPACE perfetto
#endif

// A name for a single category. Wrapped in a macro in case we need to introduce
// more fields in the future.
#define PERFETTO_CATEGORY(name) #name

// Register the set of available categories by passing a list of statically
// allocated strings to this macro.
//
// Example:
//
//   In my_tracing.h:
//
//       PERFETTO_DEFINE_CATEGORIES(
//           PERFETTO_CATEGORY(base),
//           PERFETTO_CATEGORY(v8),
//           PERFETTO_CATEGORY(cc));
//
//   In my_tracing.cc:
//
//       #include "my_tracing.h"
//       PERFETTO_CATEGORY_STATIC_STORAGE();
//
// Each category has one enabled/disabled bit per possible data source instance.
// The bits are packed, i.e., each byte holds the state for 8 instances. To
// improve cache locality, the bits for each instance are stored separately from
// the names of the categories:
//
//   byte 0                      byte 1
//   (inst0, inst1, ..., inst7), (inst0, inst1, ..., inst7)
//
#define PERFETTO_DEFINE_CATEGORIES(...)                                        \
  namespace PERFETTO_CATEGORY_NAMESPACE {                                      \
  constexpr ::perfetto::internal::TrackEventCategory kPerfettoCategories[] = { \
      __VA_ARGS__};                                                            \
  constexpr size_t kPerfettoCategoryCount =                                    \
      sizeof(kPerfettoCategories) / sizeof(kPerfettoCategories[0]);            \
  extern std::atomic<uint8_t>                                                  \
      g_perfetto_category_state_storage[kPerfettoCategoryCount];               \
  constexpr ::perfetto::internal::TrackEventCategoryRegistry                   \
      kPerfettoCategoryRegistry(kPerfettoCategoryCount,                        \
                                &kPerfettoCategories[0],                       \
                                &g_perfetto_category_state_storage[0]);        \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

// Allocate storage for each category by using this macro once per category
// namespace.
#define PERFETTO_CATEGORY_STATIC_STORAGE()                       \
  namespace PERFETTO_CATEGORY_NAMESPACE {                        \
  std::atomic<uint8_t>                                           \
      g_perfetto_category_state_storage[kPerfettoCategoryCount]; \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

// At compile time, turns a category name represented by a static string into an
// index into the current category registry. An build error will be generated if
// the category hasn't been registered. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_GET_CATEGORY_INDEX(category)                        \
  ::perfetto::internal::TrackEventCategoryRegistry::Validate<        \
      ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.Find( \
          category)>()

#define PERFETTO_GET_CATEGORY(category)                                 \
  ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.GetCategory( \
      PERFETTO_CATEGORY_INDEX(category))

#define PERFETTO_GET_CATEGORY_STATE(category)                                \
  ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.GetCategoryState( \
      PERFETTO_CATEGORY_INDEX(category))

namespace perfetto {
namespace internal {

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
  constexpr TrackEventCategoryRegistry(size_t category_count,
                                       const TrackEventCategory* categories,
                                       std::atomic<uint8_t>* state_storage)
      : categories_(categories),
        category_count_(category_count),
        state_storage_(state_storage) {
    static_assert(
        sizeof(state_storage[0].load()) * 8 >= kMaxDataSourceInstances,
        "The category state must have enough bits for all possible data source "
        "instances");
  }

  size_t category_count() const { return category_count_; }

  // Returns a category based on its index.
  const TrackEventCategory* GetCategory(size_t index) const;

  // Turn tracing on or off for the given category in a track event data source
  // instance.
  void EnableCategoryForInstance(size_t category_index,
                                 uint32_t instance_index) const;
  void DisableCategoryForInstance(size_t category_index,
                                  uint32_t instance_index) const;

  constexpr std::atomic<uint8_t>* GetCategoryState(
      size_t category_index) const {
    return &state_storage_[category_index];
  }

  // uint32_t GetEnabledInstancesForCategory(size_t category_index,
  // std::memory_order memory_order) const { PERFETTO_DCHECK(category_index <
  // kMaxCategories); return state_storage_[category_index].load(memory_order);
  //}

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

 private:
  // TODO(skyostil): Make the compile-time routines nicer with C++14.
  static constexpr bool StringEq(const char* a, const char* b) {
    return *a != *b ? false
                    : (!*a || !*b) ? (*a == *b) : StringEq(a + 1, b + 1);
  }

  const TrackEventCategory* const categories_;
  const size_t category_count_;
  std::atomic<uint8_t>* const state_storage_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CATEGORY_REGISTRY_H_
