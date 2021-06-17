/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "tools/proto_merger/proto_merger.h"

#include <unordered_set>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace proto_merger {
namespace {

template <typename Key, typename Value>
base::Optional<Value> FindInMap(const std::unordered_map<Key, Value>& map,
                                const Key& key) {
  auto it = map.find(key);
  return it == map.end() ? base::nullopt : base::make_optional(it->second);
}

template <typename T>
const T* FindByName(const std::vector<T>& items, const std::string& name) {
  for (const auto& item : items) {
    if (item.name == name)
      return &item;
  }
  return nullptr;
}

template <typename T>
std::vector<T> ComputeDeletedByName(const std::vector<T>& input,
                                    const std::vector<T>& sot) {
  std::vector<T> deleted;
  std::unordered_set<std::string> seen;
  for (const auto& sot_item : sot) {
    auto* item = FindByName(input, sot_item.name);
    if (!item)
      continue;
    seen.insert(item->name);
  }

  for (const auto& input_item : input) {
    if (seen.count(input_item.name))
      continue;
    deleted.emplace_back(input_item);
  }
  return deleted;
}

template <typename T>
const T* FindByNumber(const std::vector<T>& items, int number) {
  for (const auto& item : items) {
    if (item.number == number)
      return &item;
  }
  return nullptr;
}

template <typename T>
std::vector<T> ComputeDeletedByNumber(const std::vector<T>& input,
                                      const std::vector<T>& sot) {
  std::vector<T> deleted;
  std::unordered_set<int> seen;
  for (const auto& sot_item : sot) {
    auto* item = FindByNumber(input, sot_item.number);
    if (!item)
      continue;
    seen.insert(item->number);
  }

  for (const auto& input_item : input) {
    if (seen.count(input_item.number))
      continue;
    deleted.emplace_back(input_item);
  }
  return deleted;
}

template <typename T>
void MergeComments(const T&, const T& sot, T& out) {
  out.leading_comments = sot.leading_comments;
  out.trailing_comments = sot.trailing_comments;
}

ProtoFile::Enum::Value MergeEnumValue(const ProtoFile::Enum::Value& input,
                                      const ProtoFile::Enum::Value& sot) {
  PERFETTO_CHECK(input.number == sot.number);

  ProtoFile::Enum::Value out;
  MergeComments(input, sot, out);

  // Get the name from the source of truth.
  out.name = sot.name;

  // Get everything else from the input.
  out.number = input.number;
  out.options = input.options;
  return out;
}

ProtoFile::Enum MergeEnum(const ProtoFile::Enum& input,
                          const ProtoFile::Enum& sot) {
  PERFETTO_CHECK(input.name == sot.name);

  ProtoFile::Enum out;

  MergeComments(input, sot, out);
  out.name = input.name;

  for (const auto& sot_value : sot.values) {
    auto* value = FindByNumber(input.values, sot_value.number);
    out.values.emplace_back(value ? MergeEnumValue(*value, sot_value)
                                  : sot_value);
  }
  out.deleted_values = ComputeDeletedByNumber(input.values, sot.values);
  return out;
}

std::vector<ProtoFile::Enum> MergeEnums(
    const std::vector<ProtoFile::Enum>& input,
    const std::vector<ProtoFile::Enum>& sot,
    const std::unordered_set<std::string>& allowlist) {
  std::vector<ProtoFile::Enum> out;
  for (const auto& sot_en : sot) {
    auto* en = FindByName(input, sot_en.name);
    if (!en) {
      if (allowlist.count(sot_en.name))
        out.emplace_back(sot_en);
      continue;
    }
    out.emplace_back(MergeEnum(*en, sot_en));
  }
  return out;
}

base::Status MergeField(const ProtoFile::Field& input,
                        const ProtoFile::Field& sot,
                        ProtoFile::Field& out) {
  PERFETTO_CHECK(input.number == sot.number);

  if (input.packageless_type != sot.packageless_type) {
    return base::ErrStatus(
        "The type of field with id %d and name %s (SOT name: %s) changed from "
        "%s to %s. Please resolve conflict manually before rerunning.",
        input.number, input.name.c_str(), sot.name.c_str(),
        input.packageless_type.c_str(), sot.packageless_type.c_str());
  }
  PERFETTO_CHECK(input.type == sot.type);

  MergeComments(input, sot, out);

  // Get the label and the name from the source of truth.
  out.label = sot.label;
  out.name = sot.name;

  // Get everything else from the input.
  out.number = input.number;
  out.options = input.options;
  out.packageless_type = input.packageless_type;
  out.type = input.type;

  return base::OkStatus();
}

base::Status MergeFields(const std::vector<ProtoFile::Field>& input,
                         const std::vector<ProtoFile::Field>& sot,
                         const std::unordered_set<int>& allowlist,
                         std::vector<ProtoFile::Field>& out) {
  for (const auto& sot_field : sot) {
    auto* field = FindByNumber(input, sot_field.number);
    if (!field) {
      if (allowlist.count(sot_field.number))
        out.emplace_back(sot_field);
      continue;
    }
    ProtoFile::Field out_field;
    base::Status status = MergeField(*field, sot_field, out_field);
    if (!status.ok())
      return status;
    out.emplace_back(std::move(out_field));
  }
  return base::OkStatus();
}

// We call both of these just "Merge" so that |MergeRecursive| below can
// reference them with the same name.
base::Status Merge(const ProtoFile::Oneof& input,
                   const ProtoFile::Oneof& sot,
                   const Allowlist::Oneof& allowlist,
                   ProtoFile::Oneof& out);

base::Status Merge(const ProtoFile::Message& input,
                   const ProtoFile::Message& sot,
                   const Allowlist::Message& allowlist,
                   ProtoFile::Message& out);

template <typename T, typename AllowlistType>
base::Status MergeRecursive(
    const std::vector<T>& input,
    const std::vector<T>& sot,
    const std::unordered_map<std::string, AllowlistType>& allowlist_map,
    std::vector<T>& out) {
  for (const auto& sot_item : sot) {
    auto opt_allowlist = FindInMap(allowlist_map, sot_item.name);
    auto* item = FindByName(input, sot_item.name);
    if (!item && !opt_allowlist)
      continue;

    // If the input value doesn't exist, create a fake "input" that we can pass
    // to the merge functon. This should basically be overwritten by everything
    // from the SOT.
    T input_or_fake;
    if (item) {
      input_or_fake = *item;
    } else {
      input_or_fake.name = sot_item.name;
    }

    auto allowlist = opt_allowlist.value_or(AllowlistType{});
    T out_item;
    auto status = Merge(input_or_fake, sot_item, allowlist, out_item);
    if (!status.ok())
      return status;
    out.emplace_back(std::move(out_item));
  }
  return base::OkStatus();
}

base::Status Merge(const ProtoFile::Oneof& input,
                   const ProtoFile::Oneof& sot,
                   const Allowlist::Oneof& allowlist,
                   ProtoFile::Oneof& out) {
  PERFETTO_CHECK(input.name == sot.name);

  MergeComments(input, sot, out);
  out.name = input.name;

  out.deleted_fields = ComputeDeletedByNumber(input.fields, sot.fields);
  return MergeFields(input.fields, sot.fields, allowlist, out.fields);
}

base::Status Merge(const ProtoFile::Message& input,
                   const ProtoFile::Message& sot,
                   const Allowlist::Message& allowlist,
                   ProtoFile::Message& out) {
  PERFETTO_CHECK(input.name == sot.name);

  MergeComments(input, sot, out);
  out.name = input.name;

  out.deleted_enums = ComputeDeletedByName(input.enums, sot.enums);
  out.deleted_nested_messages =
      ComputeDeletedByName(input.nested_messages, sot.nested_messages);
  out.deleted_oneofs = ComputeDeletedByName(input.oneofs, sot.oneofs);
  out.deleted_fields = ComputeDeletedByNumber(input.fields, sot.fields);

  out.enums = MergeEnums(input.enums, sot.enums, allowlist.enums);

  auto status = MergeRecursive(input.nested_messages, sot.nested_messages,
                               allowlist.nested_messages, out.nested_messages);
  if (!status.ok())
    return status;

  status =
      MergeRecursive(input.oneofs, sot.oneofs, allowlist.oneofs, out.oneofs);
  if (!status.ok())
    return status;

  return MergeFields(input.fields, sot.fields, allowlist.fields, out.fields);
}

}  // namespace

base::Status MergeProtoFiles(const ProtoFile& input,
                             const ProtoFile& sot,
                             const Allowlist& allowlist,
                             ProtoFile& out) {
  out.deleted_enums = ComputeDeletedByName(input.enums, sot.enums);
  out.deleted_messages = ComputeDeletedByName(input.messages, sot.messages);

  out.enums = MergeEnums(input.enums, sot.enums, allowlist.enums);
  return MergeRecursive(input.messages, sot.messages, allowlist.messages,
                        out.messages);
}

}  // namespace proto_merger
}  // namespace perfetto
