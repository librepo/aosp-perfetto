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

#ifndef SRC_PROTOVM_RW_PROTO_H_
#define SRC_PROTOVM_RW_PROTO_H_

#include <memory>
#include <variant>

#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"

#include "src/protovm/allocator.h"
#include "src/protovm/map.h"
#include "src/protovm/node.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

class RwProto {
 public:
  using AllocatorType = Allocator<Node>;

  class Cursor {
   public:
    class RepeatedFieldIterator {
     public:
      RepeatedFieldIterator() : allocator_{nullptr}, it_{} {}

      explicit RepeatedFieldIterator(AllocatorType& allocator, Map::Iterator it)
          : allocator_{&allocator}, it_{it} {}

      RepeatedFieldIterator& operator++() {
        ++it_;
        return *this;
      }

      Cursor operator*() const {
        auto& map_node = *it_;
        auto* map_value = map_node.Get<Node::MapNode>()->value;
        return Cursor{map_value, allocator_};
      }

      explicit operator bool() const { return static_cast<bool>(it_); }

     private:
      AllocatorType* allocator_;
      Map::Iterator it_;
    };

    Cursor() = default;

    explicit Cursor(Node* node, Allocator<Node>* allocator)
        : node_{node}, allocator_{allocator} {}

    std::tuple<bool, Status> HasField(uint32_t field_id) {
      // Eagerly decompose bytes because the field being tested will be entered
      // later anyways. See Executor::EnterField().
      auto status = ConvertToMessageIfNeeded(*node_);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                         std::make_tuple(false, status));
      auto* message = node_->Get<Node::Message>();
      bool found = message->field_id_to_node.Find(field_id) != nullptr;
      return {found, Status::kOk};
    }

    Status EnterField(uint32_t field_id) {
      auto [node, status] = FindOrCreateMessageField(node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      if (node->Get<Node::IndexedRepeatedField>()) {
        PERFETTO_ELOG(
            "Attempted to enter field (id=%u) as a simple field but it is an "
            "indexed repeated field",
            field_id);
        return Status::kAbort;
      }

      if (node->Get<Node::MappedRepeatedField>()) {
        PERFETTO_ELOG(
            "Attempted to enter field (id=%u) as a simple field but it is an "
            "indexed repeated field",
            field_id);
        return Status::kAbort;
      }

      node_ = node;
      return Status::kOk;
    }

    Status EnterRepeatedField(uint32_t field_id, uint32_t index) {
      auto [message_field, status_message_field] =
          FindOrCreateMessageField(node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_message_field);

      auto status = ConvertToIndexedRepeatedFieldIfNeeded(message_field);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      auto [repeated_field, status_indexed_field] =
          FindOrCreateIndexedRepeatedField(message_field, index);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_indexed_field);

      node_ = repeated_field;

      return Status::kOk;
    }

    std::tuple<RepeatedFieldIterator, Status> IterateRepeatedField(
        uint32_t field_id) {
      auto status_convertion_to_message = ConvertToMessageIfNeeded(*node_);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status_convertion_to_message,
          std::make_tuple(RepeatedFieldIterator{},
                          status_convertion_to_message));

      auto* message = node_->Get<Node::Message>();
      auto* map_node = message->field_id_to_node.Find(field_id);

      if (!map_node) {
        return {RepeatedFieldIterator{}, Status::kOk};
      }

      auto* map_value = map_node->Get<Node::MapNode>()->value;
      auto status_convertion_to_repeated_field =
          ConvertToIndexedRepeatedFieldIfNeeded(map_value);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status_convertion_to_repeated_field,
          std::make_tuple(RepeatedFieldIterator{},
                          status_convertion_to_repeated_field));

      return {RepeatedFieldIterator{*allocator_,
                                    map_value->Get<Node::IndexedRepeatedField>()
                                        ->index_to_node.Iterate()},
              Status::kOk};
    }

    Status EnterMappedRepeatedField(uint32_t field_id,
                                    uint32_t map_key_field_id,
                                    uint64_t key) {
      auto [message_field, status_message_field] =
          FindOrCreateMessageField(node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_message_field);

      auto status_conversion =
          ConvertToMappedRepeatedFieldIfNeeded(message_field, map_key_field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_conversion);

      auto [repeated_field, status_indexed_field] =
          FindOrCreateMappedRepeatedField(message_field, key);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_indexed_field);

      node_ = repeated_field;

      return Status::kOk;
    }

    std::tuple<uint64_t, Status> GetVarInt() const {
      auto* varint = node_->Get<Node::VarInt>();
      if (!varint) {
        return {0, Status::kAbort};
      }
      return {varint->value, Status::kOk};
    }

    Status SetBytes(protozero::ConstBytes data) {
      if (node_->Get<Node::VarInt>()) {
        PERFETTO_ELOG(
            "Attempted \"set bytes\" operation but node has VarInt type");
        return Status::kAbort;
      }

      auto [bytes, status] = Node::Bytes::From(*allocator_, data);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      node_->value = Node::Bytes{bytes};
      return Status::kOk;
    }

    Status SetVarInt(uint64_t value) {
      node_->value = Node::VarInt{value};
      return Status::kOk;
    }

    Status Merge(protozero::ConstBytes data) {
      bool is_compatible_wire_type = node_->Get<Node::Empty>() ||
                                     node_->Get<Node::Message>() ||
                                     node_->Get<Node::Bytes>();
      if (!is_compatible_wire_type) {
        PERFETTO_ELOG("Attempted MERGE operation but node has type %s",
                      node_->GetTypeName());
        return Status::kAbort;
      }

      if (data.size == 0) {
        return Status::kOk;
      }

      auto status = ConvertToMessageIfNeeded(*node_);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
      auto* message = node_->Get<Node::Message>();

      protozero::ProtoDecoder decoder(data);

      for (auto field = decoder.ReadField(); field.valid();
           field = decoder.ReadField()) {
        auto [map_value, status_create_map_value] = CreateNodeFromField(field);
        PERFETTO_RETURN_IF_STATUS_NOT_OK(status_create_map_value);

        // TODO: handle repeated fields. Now the last repeated field simply
        // overwrites everything else with the same field id.

        auto* map_node = message->field_id_to_node.Find(field.id());

        if (map_node) {
          Node::Delete(map_node->Get<Node::MapNode>()->value, *allocator_);
          map_node->Get<Node::MapNode>()->value = map_value;
        } else {
          map_node =
              Node::Create<Node::MapNode>(*allocator_, field.id(), map_value);
          if (!map_node) {
            Node::Delete(map_value, *allocator_);
            return Status::kAbort;
          }
          message->field_id_to_node.Insert(*map_node);
        }
      }

      return Status::kOk;
    }

    Status Delete() {
      // TODO: keep track of node's parent and implement full node deletion
      Node::DeleteReferencedNodes(node_, *allocator_);
      node_->value = Node::Empty{};
      return Status::kOk;
    }

   private:
    Status ConvertToMessageIfNeeded(Node& node) {
      if (node.Get<Node::Message>()) {
        return Status::kOk;
      }

      if (node.Get<Node::Empty>()) {
        node.value = Node::Message{};
        return Status::kOk;
      }

      auto* bytes = node.Get<Node::Bytes>();
      if (!bytes) {
        PERFETTO_ELOG("Attempted conversion to message but node has type %s",
                      node.GetTypeName());
        return Status::kAbort;
      }

      Node::Message message;

      protozero::ProtoDecoder decoder(protozero::ConstBytes{
          static_cast<const uint8_t*>(bytes->data), bytes->size});

      for (auto field = decoder.ReadField(); field.valid();
           field = decoder.ReadField()) {
        auto [map_value, status_create_map_value] = CreateNodeFromField(field);
        if (status_create_map_value != Status::kOk) {
          auto node_tmp = Node{message};
          Node::DeleteReferencedNodes(&node_tmp, *allocator_);
          return status_create_map_value;
        }

        auto* map_node = message.field_id_to_node.Find(field.id());

        // First occurrence of this field id. Just insert a new field into the
        // map.
        if (!map_node) {
          map_node =
              Node::Create<Node::MapNode>(*allocator_, field.id(), map_value);
          if (!map_node) {
            auto node_tmp = Node{message};
            Node::DeleteReferencedNodes(&node_tmp, *allocator_);
            Node::Delete(map_value, *allocator_);
            return Status::kAbort;
          }
          message.field_id_to_node.Insert(*map_node);
          continue;
        }

        // Nth occurrence of this field id:
        // 1. Make sure we have an IndexedRepeatedField node
        // 2. Insert into the IndexedRepeatedField's map
        auto status_conversion = ConvertToIndexedRepeatedFieldIfNeeded(
            map_node->Get<Node::MapNode>()->value);
        if (status_conversion != Status::kOk) {
          auto node_tmp = Node{message};
          Node::DeleteReferencedNodes(&node_tmp, *allocator_);
          Node::Delete(map_value, *allocator_);
          return status_conversion;
        }

        // TODO: pass ownership into function and forget about deallocations (?)
        // (use a custom UniquePtr to do that)
        auto status_insertion = AppendIndexedRepeatedField(
            map_node->Get<Node::MapNode>()->value, map_value);
        if (status_insertion != Status::kOk) {
          auto node_tmp = Node{message};
          Node::DeleteReferencedNodes(&node_tmp, *allocator_);
          Node::Delete(map_value, *allocator_);
          return status_insertion;
        }
      }

      node.value = message;
      return Status::kOk;
    }

    std::tuple<Node*, Status> CreateNodeFromField(protozero::Field field) {
      Node* node;

      switch (field.type()) {
        case protozero::proto_utils::ProtoWireType::kLengthDelimited: {
          auto [field_bytes, status] =
              Node::Bytes::From(*allocator_, field.as_bytes());
          PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                             std::make_tuple(nullptr, status));
          node = Node::Create<Node::Bytes>(*allocator_, field_bytes);
          if (!node) {
            allocator_->DeallocateBytes(field_bytes.data, field_bytes.size);
            return {nullptr, Status::kAbort};
          }
          break;
        }
        case protozero::proto_utils::ProtoWireType::kVarInt: {
          node = Node::Create<Node::VarInt>(*allocator_, field.as_uint64());
          if (!node) {
            return {nullptr, Status::kAbort};
          }
          break;
        }
        case protozero::proto_utils::ProtoWireType::kFixed32:
        case protozero::proto_utils::ProtoWireType::kFixed64: {
          // TODO: support fixed32 and fixed64 as well
          return {nullptr, Status::kAbort};
        }
      }

      return {node, Status::kOk};
    }

    Status ConvertToMappedRepeatedFieldIfNeeded(Node* node,
                                                uint32_t map_key_field_id) {
      if (node->Get<Node::MappedRepeatedField>()) {
        return Status::kOk;
      }

      if (node->Get<Node::Empty>()) {
        node->value = Node::MappedRepeatedField{};
        return Status::kOk;
      }

      if (node->Get<Node::Bytes>() || node->Get<Node::Message>()) {
        auto [key, status] = ReadVarIntField(*node, map_key_field_id);
        PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

        auto* clone = Node::ShallowClone(*allocator_, *node);
        if (!clone) {
          return Status::kAbort;
        }

        auto* map_node = Node::Create<Node::MapNode>(*allocator_, key, clone);
        if (!map_node) {
          Node::Delete(clone, *allocator_);
          return Status::kAbort;
        }

        node->value = Node::MappedRepeatedField{};
        node->Get<Node::MappedRepeatedField>()->key_to_node.Insert(*map_node);
        return Status::kOk;
      }

      if (auto* indexed = node->Get<Node::IndexedRepeatedField>()) {
        Map key_to_node;

        for (auto it = indexed->index_to_node.Iterate(); it; ++it) {
          auto& map_node = *it;

          auto [key, status] = ReadVarIntField(
              *map_node.Get<Node::MapNode>()->value, map_key_field_id);
          PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

          map_node.Get<Node::MapNode>()->key = key;
          key_to_node.Insert(map_node);
        }

        node->value = Node::MappedRepeatedField{key_to_node};

        auto& debug_map = node->Get<Node::MappedRepeatedField>()->key_to_node;
        (void)debug_map;

        return Status::kOk;
      }

      PERFETTO_ELOG(
          "Attempted to access field as MappedRepeatedField but node has type "
          "%s",
          node->GetTypeName());
      return Status::kAbort;
    }

    Status ConvertToIndexedRepeatedFieldIfNeeded(Node* node) {
      // TODO: abort if MappedRepeatedField

      if (node->Get<Node::IndexedRepeatedField>()) {
        return Status::kOk;
      }

      if (node->Get<Node::Empty>()) {
        node->value = Node::IndexedRepeatedField{};
        return Status::kOk;
      }

      auto* clone = Node::ShallowClone(*allocator_, *node);
      if (!clone) {
        return Status::kAbort;
      }

      auto* map_node = Node::Create<Node::MapNode>(
          *allocator_, static_cast<uint32_t>(0), clone);
      if (!map_node) {
        // TODO: Node::Delete(clone, *allocator_);
        return Status::kAbort;
      }

      node->value = Node::IndexedRepeatedField{};
      node->Get<Node::IndexedRepeatedField>()->index_to_node.Insert(*map_node);

      return Status::kOk;
    }

    Status AppendIndexedRepeatedField(Node* repeated_fields, Node* field) {
      auto& index_to_node =
          repeated_fields->Get<Node::IndexedRepeatedField>()->index_to_node;
      auto* map_node = Node::Create<Node::MapNode>(
          *allocator_, static_cast<uint32_t>(index_to_node.Size()), field);
      if (!map_node) {
        return Status::kAbort;
      }
      index_to_node.Insert(*map_node);
      return Status::kOk;
    }

    std::tuple<Node*, Status> FindOrCreateMessageField(Node* node,
                                                       uint32_t field_id) {
      auto status = ConvertToMessageIfNeeded(*node);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                         std::make_tuple(nullptr, status));

      auto* message = node->Get<Node::Message>();
      auto* map_node = message->field_id_to_node.Find(field_id);

      //  Add field into map if it doesn't exist yet
      if (!map_node) {
        auto* map_value = Node::Create<Node::Empty>(*allocator_);
        if (!map_value) {
          return {nullptr, Status::kAbort};
        }

        map_node =
            Node::Create<Node::MapNode>(*allocator_, field_id, map_value);
        if (!map_node) {
          Node::Delete(map_value, *allocator_);
          return {nullptr, Status::kAbort};
        }

        message->field_id_to_node.Insert(*map_node);
      }

      return {map_node->Get<Node::MapNode>()->value, Status::kOk};
    }

    std::tuple<Node*, Status> FindOrCreateIndexedRepeatedField(Node* node,
                                                               uint32_t index) {
      auto* map_node = node->Get<Node::IndexedRepeatedField>()
                           ->index_to_node.FindLastLowerOrEqual(index);

      if ((!map_node && index > 0) ||
          (map_node && index > map_node->Get<Node::MapNode>()->key + 1)) {
        return {nullptr, Status::kAbort};  // only append semantic is supported
      }

      if (map_node && map_node->Get<Node::MapNode>()->key == index) {
        return {map_node->Get<Node::MapNode>()->value, Status::kOk};
      }

      // TODO: deduplicate this kind of map insertion (?)
      auto* map_value = Node::Create<Node::Empty>(*allocator_);
      if (!map_value) {
        return {nullptr, Status::kAbort};
      }

      map_node = Node::Create<Node::MapNode>(*allocator_, index, map_value);
      if (!map_node) {
        Node::Delete(map_value, *allocator_);
        return {nullptr, Status::kAbort};
      }

      node->Get<Node::IndexedRepeatedField>()->index_to_node.Insert(*map_node);

      return {map_value, Status::kOk};
    }

    std::tuple<Node*, Status> FindOrCreateMappedRepeatedField(Node* node,
                                                              uint64_t key) {
      auto* map_node =
          node->Get<Node::MappedRepeatedField>()->key_to_node.Find(key);

      if (map_node) {
        return {map_node->Get<Node::MapNode>()->value, Status::kOk};
      }

      // TODO: deduplicate this kind of map insertion (?)
      auto* map_value = Node::Create<Node::Empty>(*allocator_);
      if (!map_value) {
        return {nullptr, Status::kAbort};
      }

      map_node = Node::Create<Node::MapNode>(*allocator_, key, map_value);
      if (!map_node) {
        Node::Delete(map_value, *allocator_);
        return {nullptr, Status::kAbort};
      }

      node->Get<Node::MappedRepeatedField>()->key_to_node.Insert(*map_node);

      return {map_value, Status::kOk};
    }

    std::tuple<uint64_t, Status> ReadVarIntField(Node& node,
                                                 uint32_t field_id) {
      if (auto* bytes = node.Get<Node::Bytes>()) {
        protozero::ProtoDecoder decoder(protozero::ConstBytes{
            static_cast<const uint8_t*>(bytes->data), bytes->size});

        for (auto field = decoder.ReadField(); field.valid();
             field = decoder.ReadField()) {
          if (field.id() != field_id) {
            continue;
          }
          if (field.type() != protozero::proto_utils::ProtoWireType::kVarInt) {
            PERFETTO_ELOG(
                "Attemtped to read VarInt (field id=%u) but field has "
                "incompatible wire type",
                field_id);
            return {0, Status::kAbort};
          }
          return {field.as_uint64(), Status::kOk};
        }
      }

      if (auto* message = node.Get<Node::Message>()) {
        auto* map_node = message->field_id_to_node.Find(field_id);
        if (!map_node) {
          return {0, Status::kAbort};
        }

        auto* field = map_node->Get<Node::MapNode>()->value;
        if (!field->Get<Node::VarInt>()) {
          return {0, Status::kAbort};
        }

        return {field->Get<Node::VarInt>()->value, Status::kOk};
      }

      PERFETTO_ELOG(
          "Attempted to read VarInt field (id=%u) but node has type %s",
          field_id, node.GetTypeName());
      return {0, Status::kAbort};
    }

    Node* node_;
    Allocator<Node>* allocator_;
  };

  explicit RwProto(const std::shared_ptr<Allocator<Node>>& allocator)
      : allocator_{allocator}, root_{Node::Create<Node::Empty>(*allocator_)} {}

  ~RwProto() { Node::Delete(root_, *allocator_); }

  Cursor Root() { return Cursor{root_, allocator_.get()}; }

  std::string SerializeAsString() const { return Serialize(root_); }

 private:
  std::shared_ptr<AllocatorType> allocator_;
  Node* root_;

  // TODO: turn this into a stream write with protozero (?) looots of
  // std::string copies are performed here
  std::string Serialize(Node* node) const {
    assert(!node->Get<Node::VarInt>());

    if (node->Get<Node::Empty>()) {
      return "";
    }

    if (auto* bytes = node->Get<Node::Bytes>()) {
      return std::string(static_cast<char*>(bytes->data), bytes->size);
    }

    protozero::HeapBuffered<protozero::Message> proto;
    auto* message = node->Get<Node::Message>();
    assert(message);

    for (auto message_fields_it = message->field_id_to_node.Iterate();
         message_fields_it; ++message_fields_it) {
      auto* field = (*message_fields_it).Get<Node::MapNode>();
      auto field_id = static_cast<uint32_t>(field->key);

      if (auto* varint = field->value->Get<Node::VarInt>()) {
        proto->AppendVarInt(field_id, varint->value);
        continue;
      }

      if (field->value->Get<Node::IndexedRepeatedField>() ||
          field->value->Get<Node::MappedRepeatedField>()) {
        Map* map;

        if (auto* indexed = field->value->Get<Node::IndexedRepeatedField>()) {
          map = &indexed->index_to_node;
        } else {
          map = &field->value->Get<Node::MappedRepeatedField>()->key_to_node;
        }

        for (auto repeated_field_it = map->Iterate(); repeated_field_it;
             ++repeated_field_it) {
          auto* repeated_field = (*repeated_field_it).Get<Node::MapNode>();
          if (auto* varint = repeated_field->value->Get<Node::VarInt>()) {
            proto->AppendVarInt(field_id, varint->value);
          } else {
            auto serialized = Serialize(repeated_field->value);
            proto->AppendBytes(field_id, serialized.data(), serialized.size());
          }
        }
        continue;
      }

      auto serialized = Serialize(field->value);
      proto->AppendBytes(field_id, static_cast<char*>(serialized.data()),
                         serialized.size());
    }

    return proto.SerializeAsString();
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_RW_PROTO_H_
