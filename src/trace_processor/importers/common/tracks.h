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
#include <variant>

#include "perfetto/ext/base/hash.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto::trace_processor::tracks {

template <typename... T>
using DimensionsT = std::tuple<T...>;

struct Name {
  StringId id = kNullStringId;
};

struct DimensionBlueprintBase {
  std::string_view name;
  bool is_cpu;
};

template <typename T>
struct DimensionBlueprintT : DimensionBlueprintBase {
  using type = T;
};

struct NameBlueprint {
  struct Auto {};
  struct Static {
    const char* name;
  };
  struct Dynamic {};
  using Name = std::variant<Auto, Static, Dynamic>;
  Name name = Auto{};
};

struct BlueprintBase {
  std::string_view classification;
  base::Hasher hasher;
  std::array<DimensionBlueprintBase, 8> dimension_blueprints;
  NameBlueprint name_blueprint;
};

template <typename... DB>
struct BlueprintT : BlueprintBase {
  using dimensions = DimensionsT<typename DB::type...>;
};

template <typename... T>
using DimensionBlueprintsT = std::tuple<T...>;

template <typename... D>
constexpr auto Dimensions(D... dimensions) {
  return DimensionsT<D...>{dimensions...};
}

constexpr auto BlueprintName() {
  return Name{StringPool::Id::Null()};
}

constexpr auto DynamicName(StringPool::Id id) {
  return Name{id};
}

template <typename... D>
constexpr auto Blueprint(const char classification[],
                         DimensionBlueprintsT<D...> dimensions = {},
                         NameBlueprint name = {}) {
  auto dims_array = std::apply(
      [](auto&&... x) { return std::array<DimensionBlueprintBase, 8>{x...}; },
      dimensions);
  return BlueprintT<D...>{{
      classification,
      base::Hasher::CreatePartial(classification),
      dims_array,
      name,
  }};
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
  return NameBlueprint{NameBlueprint::Auto{}};
}
constexpr auto StaticNameBlueprint(const char name[]) {
  return NameBlueprint{NameBlueprint::Static{name}};
}
constexpr auto DynamicNameBlueprint() {
  return NameBlueprint{NameBlueprint::Dynamic{}};
}

inline constexpr auto kGpuDimensionBlueprint =
    tracks::UintDimensionBlueprint("gpu");
inline constexpr auto kUidDimensionBlueprint =
    tracks::UintDimensionBlueprint("uid");
inline constexpr auto kCpuDimensionBlueprint =
    tracks::UintDimensionBlueprint("cpu");
inline constexpr auto kNameFromTraceDimensionBlueprint =
    tracks::StringDimensionBlueprint("name");
inline constexpr auto kLinuxDeviceDimensionBlueprint =
    tracks::StringDimensionBlueprint("linux_device");
inline constexpr auto kIrqDimensionBlueprint =
    tracks::UintDimensionBlueprint("irq");

inline constexpr auto kLegacyGlobalInstantsBlueprint =
    tracks::Blueprint("legacy_chrome_global_instants");

// The classification of a track indicates the "type of data" the track
// contains.
//
// Every track is uniquely identified by the the combination of the
// classification and a set of dimensions: classifications allow identifying a
// set of tracks with the same type of data within the whole universe of tracks
// while dimensions allow distinguishing between different tracks in that set.
#define PERFETTO_TP_TRACKS(T) \
  T(android_lmk)              \
  T(chrome_process_instant)   \
  T(cpu_capacity)             \
  T(cpu_frequency_throttle)   \
  T(cpu_frequency)            \
  T(cpu_funcgraph)            \
  T(cpu_idle_state)           \
  T(cpu_idle)                 \
  T(cpu_irq)                  \
  T(cpu_mali_irq)             \
  T(cpu_max_frequency_limit)  \
  T(cpu_min_frequency_limit)  \
  T(cpu_napi_gro)             \
  T(cpu_nr_running)           \
  T(cpu_softirq)              \
  T(cpu_stat)                 \
  T(cpu_utilization)          \
  T(gpu_frequency)            \
  T(pkvm_hypervisor)          \
  T(thread)                   \
  T(track_event)              \
  T(unknown)

#define PERFETTO_TP_TRACKS_CLASSIFICATION_ENUM(name) name,
enum TrackClassification : size_t {
  PERFETTO_TP_TRACKS(PERFETTO_TP_TRACKS_CLASSIFICATION_ENUM)
};

namespace internal {

#define PERFETTO_TP_TRACKS_CLASSIFICATION_STR(name) #name,
constexpr std::array kTrackClassificationStr{
    PERFETTO_TP_TRACKS(PERFETTO_TP_TRACKS_CLASSIFICATION_STR)};

}  // namespace internal

constexpr const char* ToString(TrackClassification c) {
  return internal::kTrackClassificationStr[c];
}

}  // namespace perfetto::trace_processor::tracks

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACKS_H_
