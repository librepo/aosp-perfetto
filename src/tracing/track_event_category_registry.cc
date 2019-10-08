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

#include "perfetto/tracing/track_event_category_registry.h"

namespace perfetto {
namespace internal {

// static
std::array<TrackEventCategoryRegistry::StateStorageUnit,
           TrackEventCategoryRegistry::kMaxCategories /
               (sizeof(TrackEventCategoryRegistry::StateStorageType) * 8)>
    TrackEventCategoryRegistry::s_approximate_state;

const TrackEventCategory* TrackEventCategoryRegistry::GetCategory(
    size_t index) const {
  PERFETTO_DCHECK(index < category_count_);
  return &categories_[index];
}

void TrackEventCategoryRegistry::EnableCategory(uint32_t instance_index,
                                                size_t category_index) const {
  WithCategoryState(instance_index, category_index,
                    [](StateStorageUnit* state, size_t mask) {
                      state->fetch_or(mask, std::memory_order_relaxed);
                    });
}

void TrackEventCategoryRegistry::DisableCategory(uint32_t instance_index,
                                                 size_t category_index) const {
  WithCategoryState(instance_index, category_index,
                    [](StateStorageUnit* state, size_t mask) {
                      state->fetch_and(~mask, std::memory_order_relaxed);
                    });
  // Note: we don't clear the approximate enable bit here since other sessions
  // for that same category may still be active.
}

void TrackEventCategoryRegistry::UpdateApproximateState(
    uint32_t instance_index) const {
  for (size_t i = 0; i < category_count_; i++) {
    if (!IsCategoryEnabled(instance_index, i))
      continue;
    WithApproximateCategoryState(i, [](StateStorageUnit* state, size_t mask) {
      state->fetch_or(mask, std::memory_order_relaxed);
    });
  }
}

// static
void TrackEventCategoryRegistry::ResetApproximateState() {
  for (auto& element : s_approximate_state)
    element.store(0u, std::memory_order_relaxed);
}

}  // namespace internal
}  // namespace perfetto
