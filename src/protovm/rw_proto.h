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
      RepeatedFieldIterator& operator++() {
        // TODO: implement
        return *this;
      }

      Cursor operator*() const {
        // TODO: implement
        return Cursor{nullptr, nullptr};
      }

      explicit operator bool() const {
        // TODO: implement
        return false;
      }
    };

    Cursor() = default;

    explicit Cursor(Node* node, Allocator<Node>* allocator)
        : node_{node}, allocator_{allocator} {}

    std::tuple<bool, Status> HasField(uint32_t field_id) {
      // Eagerly decompose bytes as the field being checked will be entered
      // later anyways. See Executor::EnterField().
      if (auto* bytes = node_->Get<Node::Bytes>()) {
        auto [message, status] = ConvertBytesToMessage(*bytes);
        PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                           std::make_tuple(false, status));
        node_->value = message;
      }

      if (node_->Get<Node::Empty>()) {
        return {false, Status::kOk};
      }

      auto* message = node_->Get<Node::Message>();
      if (!message) {
        return {false, Status::kAbort};
      }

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

      // TODO: error handling for Node::MappedRepeatedField (as above)

      node_ = node;
      return Status::kOk;
    }

    Status EnterRepeatedField(uint32_t field_id, uint32_t index) {
      auto [message_field, status_message_field] =
          FindOrCreateMessageField(node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_message_field);

      if (message_field->Get<Node::Empty>()) {
        message_field->value = Node::IndexedRepeatedField{};
      }

      // TODO: error if MappedRepeatedField

      // TODO: convert to IndexedRepeatedField
      if (!message_field->Get<Node::IndexedRepeatedField>()) {
        PERFETTO_ELOG(
            "Attempted to enter indexed repeated field (id=%u, index=%u) but "
            "node has type %s",
            field_id, index, message_field->GetName());
        return Status::kAbort;
      }

      auto [repeated_field, status_indexed_field] =
          FindOrCreateIndexedRepeatedField(message_field, index);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_indexed_field);

      node_ = repeated_field;

      return Status::kOk;
    }

    std::tuple<RepeatedFieldIterator, Status> IterateRepeatedField(uint32_t) {
      return {RepeatedFieldIterator{}, Status::kError};
    }

    std::tuple<uint64_t, Status> GetVarIntValue() const {
      auto* varint = node_->Get<Node::VarInt>();
      if (!varint) {
        return {0, Status::kAbort};
      }
      return {varint->value, Status::kOk};
    }

    Status SetBytes(protozero::ConstBytes data) {
      if (node_->Get<Node::VarInt>()) {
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

    Status Delete() {
      Node::DeleteReferencedNodes(node_, *allocator_);
      node_->value = Node::Empty{};
      return Status::kOk;
    }

   private:
    std::tuple<Node::Message, Status> ConvertBytesToMessage(
        const Node::Bytes& bytes) {
      // TODO: deallocate message's map on abort
      Node::Message message;

      protozero::ProtoDecoder decoder(protozero::ConstBytes{
          static_cast<const uint8_t*>(bytes.data), bytes.size});

      for (auto field = decoder.ReadField(); field.valid();
           field = decoder.ReadField()) {
        Node* map_value;

        switch (field.type()) {
          case protozero::proto_utils::ProtoWireType::kLengthDelimited: {
            auto [field_bytes, status] =
                Node::Bytes::From(*allocator_, field.as_bytes());
            PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
                status, std::make_tuple(message, status));
            map_value = Node::Create<Node::Bytes>(*allocator_, field_bytes);
            if (!map_value) {
              allocator_->DeallocateBytes(field_bytes.data, field_bytes.size);
              return {message, Status::kAbort};
            }
            break;
          }
          case protozero::proto_utils::ProtoWireType::kVarInt: {
            map_value =
                Node::Create<Node::VarInt>(*allocator_, field.as_uint64());
            if (!map_value) {
              return {message, Status::kAbort};
            }
            break;
          }
          case protozero::proto_utils::ProtoWireType::kFixed32:
          case protozero::proto_utils::ProtoWireType::kFixed64: {
            // TODO: support fixed32 and fixed64 as well
            return {std::move(message), Status::kAbort};
          }
        }

        auto* map_node = message.field_id_to_node.Find(field.id());

        // First occurrence of this field id. Just insert a new field into the
        // map.
        if (!map_node) {
          map_node =
              Node::Create<Node::MapNode>(*allocator_, field.id(), map_value);
          if (!map_node) {
            allocator_->DeallocateNode(map_value);
            return {message, Status::kAbort};
          }
          message.field_id_to_node.Insert(map_node);
          continue;
        }

        // Second occurrence of this field id. Let's convert the current node
        // into an IndexedRepeatedField.
        if (!map_node->Get<Node::IndexedRepeatedField>()) {
          Status status;
          status = ConvertToIndexedRepeatedField(
              map_node->Get<Node::MapNode>()->value);
          if (status != Status::kOk) {
            allocator_->DeallocateNode(map_value);
            return {message, status};
          }
        }

        // Insert field into IndexedRepeatedField
        // TODO: pass ownership into function and forget about deallocations (?)
        // (use a custom UniquePtr to do that)
        auto status = AppendIndexedRepeatedField(
            map_node->Get<Node::MapNode>()->value, map_value);
        if (status != Status::kOk) {
          allocator_->DeallocateNode(map_value);
          return {message, status};
        }
      }

      return {message, Status::kOk};
    }

    Status ConvertToIndexedRepeatedField(Node* node) {
      auto* clone = Node::Clone(*allocator_, *node);
      if (!clone) {
        return Status::kAbort;
      }

      auto* map_node = Node::Create<Node::MapNode>(
          *allocator_, static_cast<uint32_t>(0), clone);
      if (!map_node) {
        return Status::kAbort;
      }

      node->value = Node::IndexedRepeatedField{};
      node->Get<Node::IndexedRepeatedField>()->index_to_node.Insert(map_node);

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
      index_to_node.Insert(map_node);
      return Status::kOk;
    }

    std::tuple<Node*, Status> FindOrCreateMessageField(Node* node,
                                                       uint32_t field_id) {
      if (auto* bytes = node->Get<Node::Bytes>()) {
        auto [message, status] = ConvertBytesToMessage(*bytes);
        PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                           std::make_tuple(nullptr, status));
        node->value = message;
      }

      if (node->Get<Node::Empty>()) {
        node->value = Node::Message{};
      }

      auto* message = node->Get<Node::Message>();
      if (!message) {
        PERFETTO_ELOG("Attempted to enter field (id=%u) but node has type %s",
                      field_id, node->GetName());
        return {nullptr, Status::kAbort};
      }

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
          allocator_->DeallocateNode(map_value);
          return {nullptr, Status::kAbort};
        }

        message->field_id_to_node.Insert(map_node);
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
        allocator_->DeallocateNode(map_value);
        return {nullptr, Status::kAbort};
      }

      node->Get<Node::IndexedRepeatedField>()->index_to_node.Insert(map_node);

      return {map_value, Status::kOk};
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

    message->field_id_to_node.ForEach([&](Node* node) {
      auto* field = node->Get<Node::MapNode>();
      auto field_id = field->key;

      if (auto* varint = field->value->Get<Node::VarInt>()) {
        proto->AppendVarInt(field_id, varint->value);
      } else if (auto* repeated_fields =
                     field->value->Get<Node::IndexedRepeatedField>()) {
        repeated_fields->index_to_node.ForEach([&](Node* node) {
          auto* repeated_field = node->Get<Node::MapNode>();
          if (auto* varint = repeated_field->value->Get<Node::VarInt>()) {
            proto->AppendVarInt(field_id, varint->value);
          } else {
            auto serialized = Serialize(repeated_field->value);
            proto->AppendBytes(field_id, serialized.data(), serialized.size());
          }
        });
      } else {
        auto serialized = Serialize(field->value);
        proto->AppendBytes(field_id, static_cast<char*>(serialized.data()),
                           serialized.size());
      }
    });

    return proto.SerializeAsString();
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_RW_PROTO_H_
