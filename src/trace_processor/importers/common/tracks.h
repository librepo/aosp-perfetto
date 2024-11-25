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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACKS_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACKS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <tuple>

#include "perfetto/ext/base/hash.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/importers/common/tracks_internal.h"

namespace perfetto::trace_processor::tracks {

template <typename NB = NameBlueprintT::Auto, typename... D>
constexpr auto Blueprint(const char classification[],
                         DimensionBlueprintsT<D...> dimensions = {},
                         NB name = NB{}) {
  auto dims_array = std::apply(
      [](auto&&... x) { return std::array<DimensionBlueprintBase, 8>{x...}; },
      dimensions);
  return BlueprintT<NB, D...>{
      {
          classification,
          base::Hasher::CreatePartial(classification),
          dims_array,
      },
      name,
  };
}

template <typename... DimensionBlueprint>
constexpr auto DimensionBlueprints(DimensionBlueprint... dimensions) {
  return DimensionBlueprintsT<DimensionBlueprint...>{dimensions...};
}

constexpr auto UintDimensionBlueprint(const char name[]) {
  return DimensionBlueprintT<uint32_t>{{name, std::string_view(name) == "cpu"}};
}
constexpr auto StringDimensionBlueprint(const char name[]) {
  return DimensionBlueprintT<protozero::ConstChars>{{name, false}};
}

constexpr auto AutoNameBlueprint() {
  return NameBlueprintT::Auto{};
}
constexpr auto StaticNameBlueprint(const char name[]) {
  return NameBlueprintT::Static{name};
}
constexpr auto DynamicNameBlueprint() {
  return NameBlueprintT::Dynamic{};
}
template <typename Fn>
constexpr auto DimensionsFnBlueprint(Fn fn) {
  return NameBlueprintT::DimensionsFn{fn};
}

template <typename... D>
constexpr auto Dimensions(D... dimensions) {
  return DimensionsT<D...>{dimensions...};
}

constexpr nullptr_t BlueprintName() {
  return nullptr;
}
constexpr StringPool::Id DynamicName(StringPool::Id id) {
  return id;
}

}  // namespace perfetto::trace_processor::tracks

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACKS_H_
