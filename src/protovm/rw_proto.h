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

#include "perfetto/protozero/field.h"
#include "perfetto/protozero/message.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"

#include "src/protovm/allocator.h"
#include "src/protovm/intrusive_map.h"
#include "src/protovm/node.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

/*

RwProto provides an API to create and manipulate protobuf messages without
requiring prior knowledge of the schema. Meaning that protobuf messages can be
dynamically built on-the-fly, without pre-compiled .proto definitions.

Key features:

- Schema-agnostic: RwProto dynamically learns the schema as fields and messages
  are added.

- Tree-like representation: protobuf messages are represented internally as a
  tree of nodes, mirroring the nested structure of protobufs. This tree can be
  traversed and manipulated using a Cursor object.

- Fine-grained Memory Management: a centralized allocator is used to manage
  memory for nodes, ensuring good data locality and fine-grained control over
  memory usage.

Overview of RwProto's internal node structure:

                            ┌─────────┐
                            │         │
                            │ Message │
                            │         │ Map<field_id, Node*>
                            └─┬┬┬┬┬┬──┘
                              │││││└───────────────────────────────┐
                              ││││└───────────────────────┐        │
              ┌───────────────┘││└──────────────┐         │        │
              │            ┌───┘└───┐           │         │        │
              │            │    ┌───▼─────┐ ┌───▼───┐ ┌───▼───┐ ┌──▼───┐
              │            │    │         │ │       │ │       │ │      │
              │            │    │ Message │ │ Empty │ │ Bytes │ │ Int  │
              │            │    │         │ │       │ │       │ │      │
              │            │    └─────────┘ └───────┘ └───────┘ └──────┘
              │            │
              │            │
              │            │
              │            │
              │   *********▼********
              │   *                *
              │   * Mapped         *
              │   * RepeatedField  *
              │   *                *
              │   ******************  Map<key, Node*>
              │           │ │
              │       ┌───┘ └────┐
              │       │          │
              │  ┌────▼────┐ ┌───▼───┐
              │  │         │ │       │
              │  │ Message │ │ Bytes │
              │  │         │ │       │
              │  └─────────┘ └───────┘
              │
              │
              │
      ********▼*********
      *                *
      * Indexed        *
      * RepeatedField  *
      *                *
      ******************  Map<index, Node*>
            ││││
     ┌──────┘││└───────────────────┐
     │       │└───────────┐        │
     │       └──┐         │        │
     │          │         │        │
┌────▼────┐ ┌───▼───┐ ┌───▼───┐ ┌──▼─────┐
│         │ │       │ │       │ │        │
│ Message │ │ Empty │ │ Bytes │ │ Scalar │
│         │ │       │ │       │ │        │
└─────────┘ └───────┘ └───────┘ └────────┘


┌─┐
│ │  Data node: corresponds to an actual field/message in the proto schema
└─┘             and eventually becomes part of the final serialized proto.

***
* *  Structural node: used to organize and provide access to message fields.
***                   It is an internal helper and doesn't appear in the final
                      serialized proto.


Message
-------
Represents a protobuf message. It maps field_id to corresponding node/value. It
allows accessing fields as well as adding and removing them.


Empty
-----
Represents an empty or uninitialized node. It is used as a placeholder before a
node's type is determined. E.g. between an "enter field" and a "set field value"
operation.


Bytes
-----
Stores a sequence of bytes, typically representing a length-delimited protobuf
field.


Scalar
------
Stores a scalar value.


IndexedRepeatedField
--------------------
Represents a protobuf repeated field where elements are accessed by their index.


MappedRepeatedField
-------------------
Represents a protobuf repeated field where elements are accessed by a key.

*/
class RwProto {
 public:
  class Cursor {
   public:
    class RepeatedFieldIterator {
     public:
      RepeatedFieldIterator() : allocator_{nullptr}, it_{} {}

      explicit RepeatedFieldIterator(Allocator& allocator,
                                     IntrusiveMap::Iterator it)
          : allocator_{&allocator}, it_{it} {}

      RepeatedFieldIterator& operator++() {
        ++it_;
        return *this;
      }

      Cursor operator*() { return Cursor{&it_.GetValueNode(), allocator_}; }

      explicit operator bool() const { return static_cast<bool>(it_); }

     private:
      Allocator* allocator_;
      IntrusiveMap::Iterator it_;
    };

    Cursor() = default;

    explicit Cursor(Node* node, Allocator* allocator)
        : node_{node}, allocator_{allocator} {}

    std::tuple<bool, Status> HasField(uint32_t field_id) {
      // Eagerly decompose bytes because the field being tested will be entered
      // later anyways. See Executor::EnterField().
      auto status = ConvertToMessageIfNeeded(*node_);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                         std::make_tuple(false, status));
      auto* message = node_->GetIf<Node::Message>();
      bool found = static_cast<bool>(message->field_id_to_node.Find(field_id));
      return {found, Status::kOk};
    }

    Status EnterField(uint32_t field_id) {
      auto [it, status] = FindOrCreateMessageField(*node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      if (it.GetValueNode().GetIf<Node::IndexedRepeatedField>()) {
        PERFETTO_ELOG(
            "Attempted to enter field (id=%u) as a simple field but it is an "
            "indexed repeated field",
            field_id);
        return Status::kAbort;
      }

      if (it.GetValueNode().GetIf<Node::MappedRepeatedField>()) {
        PERFETTO_ELOG(
            "Attempted to enter field (id=%u) as a simple field but it is an "
            "indexed repeated field",
            field_id);
        return Status::kAbort;
      }

      holding_map_it_ = it;
      node_ = &it.GetValueNode();
      return Status::kOk;
    }

    Status EnterRepeatedField(uint32_t field_id, uint32_t index) {
      auto [message_field, status_message_field] =
          FindOrCreateMessageField(*node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_message_field);

      auto status =
          ConvertToIndexedRepeatedFieldIfNeeded(message_field.GetValueNode());
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      auto [repeated_field, status_indexed_field] =
          FindOrCreateIndexedRepeatedField(message_field.GetValueNode(), index);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_indexed_field);

      holding_map_it_ = repeated_field;
      node_ = &repeated_field.GetValueNode();

      return Status::kOk;
    }

    std::tuple<RepeatedFieldIterator, Status> IterateRepeatedField(
        uint32_t field_id) {
      auto status_convertion_to_message = ConvertToMessageIfNeeded(*node_);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status_convertion_to_message,
          std::make_tuple(RepeatedFieldIterator{},
                          status_convertion_to_message));

      auto* message = node_->GetIf<Node::Message>();
      auto it = message->field_id_to_node.Find(field_id);

      if (!it) {
        return {RepeatedFieldIterator{}, Status::kOk};
      }

      auto& map_value = it.GetValueNode();
      auto status_convertion_to_repeated_field =
          ConvertToIndexedRepeatedFieldIfNeeded(map_value);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status_convertion_to_repeated_field,
          std::make_tuple(RepeatedFieldIterator{},
                          status_convertion_to_repeated_field));

      return {RepeatedFieldIterator{*allocator_,
                                    map_value.GetIf<Node::IndexedRepeatedField>()
                                        ->index_to_node.Iterate()},
              Status::kOk};
    }

    Status EnterMappedRepeatedField(uint32_t field_id,
                                    uint32_t map_key_field_id,
                                    uint64_t key) {
      auto [message_field, status_message_field] =
          FindOrCreateMessageField(*node_, field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_message_field);

      auto status_conversion = ConvertToMappedRepeatedFieldIfNeeded(
          message_field.GetValueNode(), map_key_field_id);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_conversion);

      auto [repeated_field, status_indexed_field] =
          FindOrCreateMappedRepeatedField(&message_field.GetValueNode(), key);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_indexed_field);

      holding_map_it_ = repeated_field;
      node_ = &repeated_field.GetValueNode();

      return Status::kOk;
    }

    std::tuple<Scalar, Status> GetScalar() const {
      auto* scalar = node_->GetIf<Scalar>();
      if (!scalar) {
        return {Scalar{}, Status::kAbort};
      }
      return {*scalar, Status::kOk};
    }

    Status SetBytes(protozero::ConstBytes data) {
      if (node_->GetIf<Scalar>()) {
        PERFETTO_ELOG(
            "Attempted \"set bytes\" operation but node has Scalar type");
        return Status::kAbort;
      }

      auto [bytes, status] = allocator_->CreateBytes(data);
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

      allocator_->DeleteReferencedData(node_);
      node_->value = Node::Bytes{bytes};

      return Status::kOk;
    }

    Status SetScalar(Scalar scalar) {
      if (node_->GetIf<Node::Bytes>() || node_->GetIf<Node::Message>()) {
        PERFETTO_ELOG("Attempted \"set scalar\" operation bug node has type %s",
                      node_->GetTypeName());
        return Status::kAbort;
      }

      node_->value = scalar;
      return Status::kOk;
    }

    Status Merge(protozero::ConstBytes data) {
      bool is_compatible_wire_type = node_->GetIf<Node::Empty>() ||
                                     node_->GetIf<Node::Message>() ||
                                     node_->GetIf<Node::Bytes>();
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
      auto* message = node_->GetIf<Node::Message>();

      protozero::ProtoDecoder decoder(data);

      for (auto field = decoder.ReadField(); field.valid();
           field = decoder.ReadField()) {
        auto [map_value, status_create_map_value] = CreateNodeFromField(field);
        PERFETTO_RETURN_IF_STATUS_NOT_OK(status_create_map_value);

        // TODO: handle repeated fields. Now the last repeated field simply
        // overwrites everything else with the same field id.

        auto it = message->field_id_to_node.Find(field.id());

        if (it) {
          allocator_->Delete(&it.GetValueNode());
          it.GetMapNode().GetIf<IntrusiveMapNode>()->value = map_value;
        } else {
          auto* map_node =
              allocator_->CreateNode<IntrusiveMapNode>(field.id(), map_value);
          if (!map_node) {
            allocator_->Delete(map_value);
            return Status::kAbort;
          }
          message->field_id_to_node.Insert(*map_node);
        }
      }

      return Status::kOk;
    }

    Status Delete() {
      bool is_root_node = !holding_map_it_;
      if (is_root_node) {
        node_->value = Node::Empty{};
        return Status::kOk;
      }

      holding_map_it_.GetMap().Remove(holding_map_it_);
      allocator_->Delete(&holding_map_it_.GetMapNode());

      // DEL operation invalidates cursor

      // TODO(primiano): is the invalidation fine? During design we decided that
      // DEL would make the cursor move up to the parent node instead. However,
      // it would add complexity (and a little memory usage) as we would have to
      // track the parent of every node. The current "invalidate" semantic is
      // also consistent with the behavior STL containers.

      // TODO(kean): go through all the cursor's entry points and check whether
      // the cursor is valid before performing operations... add unit test for
      // each entry point
      node_ = nullptr;

      return Status::kOk;
    }

   private:
    Status ConvertToMessageIfNeeded(Node& node) {
      if (node.GetIf<Node::Message>()) {
        return Status::kOk;
      }

      if (node.GetIf<Node::Empty>()) {
        node.value = Node::Message{};
        return Status::kOk;
      }

      auto* bytes = node.GetIf<Node::Bytes>();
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
          Node node_tmp{message};
          allocator_->DeleteReferencedData(&node_tmp);
          return status_create_map_value;
        }

        auto it = message.field_id_to_node.Find(field.id());

        // First occurrence of this field id. Just insert a new field into the
        // map.
        if (!it) {
          auto* map_node =
              allocator_->CreateNode<IntrusiveMapNode>(field.id(), map_value);
          if (!map_node) {
            Node node_tmp{message};
            allocator_->DeleteReferencedData(&node_tmp);
            allocator_->Delete(map_value);
            return Status::kAbort;
          }
          message.field_id_to_node.Insert(*map_node);
          continue;
        }

        // Nth occurrence of this field id:
        // 1. Make sure we have an IndexedRepeatedField node
        // 2. Insert into the IndexedRepeatedField's map
        auto status_conversion =
            ConvertToIndexedRepeatedFieldIfNeeded(it.GetValueNode());
        if (status_conversion != Status::kOk) {
          Node node_tmp{message};
          allocator_->DeleteReferencedData(&node_tmp);
          allocator_->Delete(map_value);
          return status_conversion;
        }

        auto status_insertion =
            AppendIndexedRepeatedField(&it.GetValueNode(), map_value);
        if (status_insertion != Status::kOk) {
          Node node_tmp{message};
          allocator_->DeleteReferencedData(&node_tmp);
          allocator_->Delete(map_value);
          return status_insertion;
        }
      }

      allocator_->DeleteReferencedData(&node);
      node.value = message;

      return Status::kOk;
    }

    std::tuple<Node*, Status> CreateNodeFromField(protozero::Field field) {
      if (field.type() ==
          protozero::proto_utils::ProtoWireType::kLengthDelimited) {
        auto [field_bytes, status] = allocator_->CreateBytes(field.as_bytes());
        PERFETTO_RETURN_IF_STATUS_NOT_OK_2(status,
                                           std::make_tuple(nullptr, status));
        auto* node = allocator_->CreateNode<Node::Bytes>(field_bytes);
        if (!node) {
          Node node_tmp{field_bytes};
          allocator_->DeleteReferencedData(&node_tmp);
          return {nullptr, Status::kAbort};
        }

        return {node, Status::kOk};
      }

      auto* node =
          allocator_->CreateNode<Scalar>(field.type(), field.as_uint64());
      if (!node) {
        return {nullptr, Status::kAbort};
      }

      return {node, Status::kOk};
    }

    Status ConvertToMappedRepeatedFieldIfNeeded(Node& node,
                                                uint32_t map_key_field_id) {
      if (node.GetIf<Node::MappedRepeatedField>()) {
        return Status::kOk;
      }

      if (node.GetIf<Node::Empty>()) {
        node.value = Node::MappedRepeatedField{};
        return Status::kOk;
      }

      if (node.GetIf<Node::Bytes>() || node.GetIf<Node::Message>()) {
        auto [key, status] = ReadScalarField(node, map_key_field_id);
        PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

        auto* map_value = allocator_->CreateNode<Node::Empty>();
        if (!map_value) {
          return Status::kAbort;
        }

        auto* map_node =
            allocator_->CreateNode<IntrusiveMapNode>(key, map_value);
        if (!map_node) {
          allocator_->Delete(map_value);
          return Status::kAbort;
        }

        map_value->value = node.value;
        node.value = Node::MappedRepeatedField{};
        node.GetIf<Node::MappedRepeatedField>()->key_to_node.Insert(*map_node);
        return Status::kOk;
      }

      if (auto* indexed = node.GetIf<Node::IndexedRepeatedField>()) {
        IntrusiveMap key_to_node;

        for (auto it = indexed->index_to_node.Iterate(); it;) {
          auto& map_node = it.GetMapNode();
          auto& value_node = it.GetValueNode();

          it = indexed->index_to_node.Remove(it);

          auto [key, status] = ReadScalarField(value_node, map_key_field_id);
          PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

          map_node.GetIf<IntrusiveMapNode>()->key = key;
          key_to_node.Insert(map_node);
        }

        node.value = Node::MappedRepeatedField{key_to_node};

        return Status::kOk;
      }

      PERFETTO_ELOG(
          "Attempted to access field as MappedRepeatedField but node has type "
          "%s",
          node.GetTypeName());
      return Status::kAbort;
    }

    Status ConvertToIndexedRepeatedFieldIfNeeded(Node& node) {
      if (node.GetIf<Node::IndexedRepeatedField>()) {
        return Status::kOk;
      }

      if (node.GetIf<Node::MappedRepeatedField>()) {
        return Status::kAbort;
      }

      if (node.GetIf<Node::Empty>()) {
        node.value = Node::IndexedRepeatedField{};
        return Status::kOk;
      }

      auto* map_value = allocator_->CreateNode<Node::Empty>();
      if (!map_value) {
        return Status::kAbort;
      }

      auto* map_node = allocator_->CreateNode<IntrusiveMapNode>(
          static_cast<uint32_t>(0), map_value);
      if (!map_node) {
        allocator_->Delete(map_value);
        return Status::kAbort;
      }

      map_value->value = node.value;
      node.value = Node::IndexedRepeatedField{};
      node.GetIf<Node::IndexedRepeatedField>()->index_to_node.Insert(*map_node);

      return Status::kOk;
    }

    Status AppendIndexedRepeatedField(Node* repeated_fields, Node* field) {
      auto& index_to_node =
          repeated_fields->GetIf<Node::IndexedRepeatedField>()->index_to_node;
      auto* map_node = allocator_->CreateNode<IntrusiveMapNode>(
          static_cast<uint32_t>(index_to_node.Size()), field);
      if (!map_node) {
        return Status::kAbort;
      }
      index_to_node.Insert(*map_node);
      return Status::kOk;
    }

    std::tuple<IntrusiveMap::Iterator, Status> FindOrCreateMessageField(
        Node& node,
        uint32_t field_id) {
      auto status = ConvertToMessageIfNeeded(node);
      PERFETTO_RETURN_IF_STATUS_NOT_OK_2(
          status, std::make_tuple(IntrusiveMap::Iterator{}, status));

      auto* message = node.GetIf<Node::Message>();
      auto it = message->field_id_to_node.Find(field_id);

      if (!it) {
        auto* map_value = allocator_->CreateNode<Node::Empty>();
        if (!map_value) {
          return {IntrusiveMap::Iterator{}, Status::kAbort};
        }

        auto* map_node =
            allocator_->CreateNode<IntrusiveMapNode>(field_id, map_value);
        if (!map_node) {
          allocator_->Delete(map_value);
          return {IntrusiveMap::Iterator{}, Status::kAbort};
        }

        it = message->field_id_to_node.Insert(*map_node);
      }

      return {it, Status::kOk};
    }

    std::tuple<IntrusiveMap::Iterator, Status> FindOrCreateIndexedRepeatedField(
        Node& node,
        uint32_t index) {
      auto it = node.GetIf<Node::IndexedRepeatedField>()
                    ->index_to_node.FindLastLowerOrEqual(index);

      bool requires_creation_and_is_not_simple_append =
          (!it && index > 0) ||
          (it && index > it.GetMapNode().GetIf<IntrusiveMapNode>()->key + 1);
      if (requires_creation_and_is_not_simple_append) {
        return {IntrusiveMap::Iterator{}, Status::kAbort};
      }

      if (it && it.GetMapNode().GetIf<IntrusiveMapNode>()->key == index) {
        return {it, Status::kOk};
      }

      // TODO: deduplicate this kind of map insertions (?). Push into
      // IntrusiveMap (?)
      auto* map_value = allocator_->CreateNode<Node::Empty>();
      if (!map_value) {
        return {IntrusiveMap::Iterator{}, Status::kAbort};
      }

      auto* map_node =
          allocator_->CreateNode<IntrusiveMapNode>(index, map_value);
      if (!map_node) {
        allocator_->Delete(map_value);
        return {IntrusiveMap::Iterator{}, Status::kAbort};
      }

      it = node.GetIf<Node::IndexedRepeatedField>()->index_to_node.Insert(
          *map_node);

      return {it, Status::kOk};
    }

    std::tuple<IntrusiveMap::Iterator, Status> FindOrCreateMappedRepeatedField(
        Node* node,
        uint64_t key) {
      auto it = node->GetIf<Node::MappedRepeatedField>()->key_to_node.Find(key);

      if (it) {
        return {it, Status::kOk};
      }

      auto* map_value = allocator_->CreateNode<Node::Empty>();
      if (!map_value) {
        return {IntrusiveMap::Iterator{}, Status::kAbort};
      }

      auto* map_node = allocator_->CreateNode<IntrusiveMapNode>(key, map_value);
      if (!map_node) {
        allocator_->Delete(map_value);
        return {IntrusiveMap::Iterator{}, Status::kAbort};
      }

      it =
          node->GetIf<Node::MappedRepeatedField>()->key_to_node.Insert(*map_node);

      return {it, Status::kOk};
    }

    std::tuple<uint64_t, Status> ReadScalarField(Node& node,
                                                 uint32_t field_id) {
      if (auto* bytes = node.GetIf<Node::Bytes>()) {
        protozero::ProtoDecoder decoder(protozero::ConstBytes{
            static_cast<const uint8_t*>(bytes->data), bytes->size});

        auto field = decoder.ReadField();
        while (field.valid() && field.id() != field_id) {
          field = decoder.ReadField();
        }

        if (!field.valid()) {
          PERFETTO_ELOG(
              "Attempted to read scalar field (id=%u) but it is not present",
              field_id);
          return {0, Status::kAbort};
        }

        if (field.type() ==
            protozero::proto_utils::ProtoWireType::kLengthDelimited) {
          PERFETTO_ELOG("Attempted to length-delimited field (id=%u) as scalar",
                        field_id);
          return {0, Status::kAbort};
        }

        return {field.as_uint64(), Status::kOk};
      }

      if (auto* message = node.GetIf<Node::Message>()) {
        auto it = message->field_id_to_node.Find(field_id);
        if (!it) {
          PERFETTO_ELOG(
              "Attempted to read scalar field (id=%u) but it is not present",
              field_id);
          return {0, Status::kAbort};
        }

        auto* scalar = it.GetValueNode().GetIf<Scalar>();
        if (!scalar) {
          PERFETTO_ELOG(
              "Attempted to read scalar field (id=%u) from node with type %s",
              field_id, it.GetValueNode().GetTypeName());
          return {0, Status::kAbort};
        }

        return {scalar->value, Status::kOk};
      }

      PERFETTO_ELOG(
          "Attempted to read scalar field (id=%u) but parent node has type %s",
          field_id, node.GetTypeName());
      return {0, Status::kAbort};
    }

    Node* node_;
    IntrusiveMap::Iterator holding_map_it_;
    Allocator* allocator_;
  };

  explicit RwProto(Allocator& allocator)
      : allocator_{&allocator}, root_{Node::Empty{}} {}

  ~RwProto() { allocator_->DeleteReferencedData(&root_); }

  Cursor Root() { return Cursor{&root_, allocator_}; }

  std::string SerializeAsString() const {
    if (root_.GetIf<Node::Empty>()) {
      return "";
    }

    if (auto* bytes = root_.GetIf<Node::Bytes>()) {
      return std::string(static_cast<char*>(bytes->data), bytes->size);
    }

    protozero::HeapBuffered<protozero::Message> proto;
    auto* message = root_.GetIf<Node::Message>();
    assert(message);

    // TODO: remove const_cast as soon as we have decided what to do with
    // IntrusiveMap
    for (auto it =
             const_cast<IntrusiveMap&>(message->field_id_to_node).Iterate();
         it; ++it) {
      auto field_id =
          static_cast<uint32_t>(it.GetMapNode().GetIf<IntrusiveMapNode>()->key);
      SerializeField(field_id, it.GetValueNode(), *proto.get());
    }

    return proto.SerializeAsString();
  }

 private:
  void SerializeField(uint32_t field_id,
                      Node& node,
                      protozero::Message& proto) const {
    if (node.GetIf<Node::Empty>()) {
      return;
    }

    if (auto* bytes = node.GetIf<Node::Bytes>()) {
      proto.AppendBytes(field_id, bytes->data, bytes->size);
      return;
    }

    if (auto* scalar = node.GetIf<Scalar>()) {
      if (scalar->wire_type ==
          protozero::proto_utils::ProtoWireType::kFixed32) {
        proto.AppendFixed(field_id, static_cast<uint32_t>(scalar->value));
        return;
      }

      if (scalar->wire_type ==
          protozero::proto_utils::ProtoWireType::kFixed64) {
        proto.AppendFixed(field_id, static_cast<uint64_t>(scalar->value));
        return;
      }

      proto.AppendVarInt(field_id, scalar->value);
      return;
    }

    if (auto* message = node.GetIf<Node::Message>()) {
      auto* message_proto =
          proto.BeginNestedMessage<protozero::Message>(field_id);

      for (auto it = message->field_id_to_node.Iterate(); it; ++it) {
        auto message_field_id =
            static_cast<uint32_t>(it.GetMapNode().GetIf<IntrusiveMapNode>()->key);

        SerializeField(message_field_id, it.GetValueNode(), *message_proto);
      }
    }

    if (node.GetIf<Node::IndexedRepeatedField>() ||
        node.GetIf<Node::MappedRepeatedField>()) {
      IntrusiveMap* map;
      if (auto* indexed = node.GetIf<Node::IndexedRepeatedField>()) {
        map = &indexed->index_to_node;
      } else {
        map = &node.GetIf<Node::MappedRepeatedField>()->key_to_node;
      }

      for (auto it = map->Iterate(); it; ++it) {
        SerializeField(field_id, it.GetValueNode(), proto);
      }
    }
  }

  Allocator* allocator_;
  Node root_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_RW_PROTO_H_
