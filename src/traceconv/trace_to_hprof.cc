/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/traceconv/trace_to_hprof.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/endian.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/traceconv/utils.h"

// Spec
// http://hg.openjdk.java.net/jdk6/jdk6/jdk/raw-file/tip/src/share/demo/jvmti/hprof/manual.html#Basic_Type
// Parser
// https://cs.android.com/android/platform/superproject/main/+/main:art/tools/ahat/src/main/com/android/ahat/heapdump/Parser.java

namespace perfetto {
namespace trace_to_text {

namespace {
constexpr char kHeader[] = "JAVA PROFILE 1.0.2";
constexpr uint32_t kIdSz = 8;
constexpr uint32_t kStackTraceSerialNumber = 1;

// HPROF tags
constexpr uint8_t HPROF_UTF8 = 0x01;
constexpr uint8_t HPROF_LOAD_CLASS = 0x02;
constexpr uint8_t HPROF_STACK_TRACE = 0x05;
constexpr uint8_t HPROF_HEAP_DUMP = 0x0C;
// constexpr uint8_t HPROF_HEAP_DUMP_SEGMENT = 0x1C;
constexpr uint8_t HPROF_HEAP_DUMP_END = 0x2C;

// HPROF heap dump subtags
constexpr uint8_t HPROF_GC_ROOT_JNI_GLOBAL = 0x01;
constexpr uint8_t HPROF_GC_ROOT_JNI_LOCAL = 0x02;
constexpr uint8_t HPROF_GC_ROOT_JAVA_FRAME = 0x03;
constexpr uint8_t HPROF_GC_ROOT_NATIVE_STACK = 0x04;
constexpr uint8_t HPROF_GC_ROOT_STICKY_CLASS = 0x05;
constexpr uint8_t HPROF_GC_ROOT_THREAD_BLOCK = 0x06;
constexpr uint8_t HPROF_GC_ROOT_MONITOR_USED = 0x07;
constexpr uint8_t HPROF_GC_ROOT_THREAD_OBJ = 0x08;
constexpr uint8_t HPROF_GC_CLASS_DUMP = 0x20;
constexpr uint8_t HPROF_GC_INSTANCE_DUMP = 0x21;
constexpr uint8_t HPROF_GC_OBJ_ARRAY_DUMP = 0x22;
constexpr uint8_t HPROF_GC_PRIM_ARRAY_DUMP = 0x23;

// Java type values
constexpr uint8_t HPROF_PRIMITIVE_OBJECT = 2;
constexpr uint8_t HPROF_PRIMITIVE_BOOLEAN = 4;
constexpr uint8_t HPROF_PRIMITIVE_CHAR = 5;
constexpr uint8_t HPROF_PRIMITIVE_FLOAT = 6;
constexpr uint8_t HPROF_PRIMITIVE_DOUBLE = 7;
constexpr uint8_t HPROF_PRIMITIVE_BYTE = 8;
constexpr uint8_t HPROF_PRIMITIVE_SHORT = 9;
constexpr uint8_t HPROF_PRIMITIVE_INT = 10;
constexpr uint8_t HPROF_PRIMITIVE_LONG = 11;

// Size of primitive types
constexpr uint32_t kObjectSize = kIdSz;
constexpr uint32_t kBooleanSize = 1;
constexpr uint32_t kCharSize = 2;
constexpr uint32_t kFloatSize = 4;
constexpr uint32_t kDoubleSize = 8;
constexpr uint32_t kByteSize = 1;
constexpr uint32_t kShortSize = 2;
constexpr uint32_t kIntSize = 4;
constexpr uint32_t kLongSize = 8;

uint32_t GetPrimitiveTypeSize(uint8_t type) {
  switch (type) {
    case HPROF_PRIMITIVE_OBJECT:
      return kObjectSize;
    case HPROF_PRIMITIVE_BOOLEAN:
      return kBooleanSize;
    case HPROF_PRIMITIVE_CHAR:
      return kCharSize;
    case HPROF_PRIMITIVE_FLOAT:
      return kFloatSize;
    case HPROF_PRIMITIVE_DOUBLE:
      return kDoubleSize;
    case HPROF_PRIMITIVE_BYTE:
      return kByteSize;
    case HPROF_PRIMITIVE_SHORT:
      return kShortSize;
    case HPROF_PRIMITIVE_INT:
      return kIntSize;
    case HPROF_PRIMITIVE_LONG:
      return kLongSize;
    default:
      PERFETTO_FATAL("Unknown primitive type: %d", type);
      return 0;
  }
}

class BigEndianBuffer {
 public:
  void WriteId(uint64_t val) {
    // Assuming ID is a 64-bit value, otherwise use appropriate WriteUX method
    WriteU8(val);
  }

  void WriteU8(uint64_t val) {
    val = base::HostToBE64(val);
    // Direct append to buffer instead of going through the byte-by-byte Write
    AppendToBuffer(reinterpret_cast<char*>(&val), sizeof(uint64_t));
  }

  void WriteU4(uint32_t val) {
    val = base::HostToBE32(val);
    AppendToBuffer(reinterpret_cast<char*>(&val), sizeof(uint32_t));
  }

  void SetU4(uint32_t val, size_t pos) {
    val = base::HostToBE32(val);
    PERFETTO_CHECK(pos + 4 <= buf_.size());
    memcpy(buf_.data() + pos, &val, sizeof(uint32_t));
  }

  void WriteU2(uint16_t val) {
    val = base::HostToBE16(val);
    AppendToBuffer(reinterpret_cast<char*>(&val), sizeof(uint16_t));
  }

  void WriteByte(uint8_t val) { buf_.emplace_back(val); }

  // For non-numeric data that doesn't need endianness conversion
  void Write(const char* val, uint32_t sz) { AppendToBuffer(val, sz); }

  size_t written() const { return buf_.size(); }
  const char* data() const { return buf_.data(); }

  void Flush(std::ostream* out) const {
    out->write(buf_.data(), static_cast<std::streamsize>(buf_.size()));
  }

 private:
  void AppendToBuffer(const char* data, size_t size) {
    buf_.insert(buf_.end(), data, data + size);
  }

  std::vector<char> buf_;
};

class HprofWriter {
 public:
  HprofWriter(std::ostream* output) : output_(output) {}

  void WriteBuffer(const BigEndianBuffer& buf) { buf.Flush(output_); }

  void WriteRecord(const uint8_t type,
                   const std::function<void(BigEndianBuffer*)>&& writer) {
    BigEndianBuffer buf;
    buf.WriteByte(type);
    // ts offset
    buf.WriteU4(0);
    // size placeholder
    buf.WriteU4(0);
    writer(&buf);
    uint32_t record_sz = static_cast<uint32_t>(buf.written() - 9);
    buf.SetU4(record_sz, 5);
    WriteBuffer(buf);
  }

 private:
  std::ostream* output_;
};

struct FieldInfo {
  uint64_t name_id;
  uint8_t type;
};

// A Class from the heap dump.
class ClassData {
 public:
  ClassData() : class_name_string_id_(0), instance_size_(0) {}
  ClassData(uint64_t class_name_string_id)
      : class_name_string_id_(class_name_string_id), instance_size_(0) {}

  // Set the superclass for this class
  void SetSuperClass(uint64_t superclass_id) { superclass_id_ = superclass_id; }

  // Set the instance size for this class
  void SetInstanceSize(uint32_t size) { instance_size_ = size; }

  uint32_t GetInstanceSize() const { return instance_size_; }

  const std::vector<FieldInfo>& GetInstanceFields() const {
    return instance_fields_;
  }

  std::optional<uint64_t> GetSuperClassId() const { return superclass_id_; }

  // Set the class loader ID
  void SetClassLoaderId(uint64_t id) { class_loader_id_ = id; }

  // Add a static field to this class
  void AddStaticField(uint64_t name_id, uint8_t type) {
    static_fields_.push_back({name_id, type});
  }

  // Add an instance field to this class
  void AddInstanceField(uint64_t name_id, uint8_t type) {
    instance_fields_.push_back({name_id, type});
  }

  uint64_t GetClassNameId() const { return class_name_string_id_; }

  // Writes a HPROF LOAD_CLASS record for this Class
  void WriteHprofLoadClass(HprofWriter* writer,
                           uint64_t class_object_id,
                           uint32_t class_serial_number) const {
    writer->WriteRecord(HPROF_LOAD_CLASS, [class_object_id, class_serial_number,
                                           this](BigEndianBuffer* buf) {
      buf->WriteU4(class_serial_number);
      buf->WriteId(class_object_id);
      buf->WriteU4(kStackTraceSerialNumber);
      buf->WriteId(class_name_string_id_);
    });
  }

  void WriteClassDumpData(BigEndianBuffer* buf,
                          uint64_t class_object_id) const {
    // HPROF_GC_CLASS_DUMP tag
    buf->WriteByte(HPROF_GC_CLASS_DUMP);

    // class object ID
    buf->WriteId(class_object_id);

    // stack trace serial number
    buf->WriteU4(kStackTraceSerialNumber);

    // super class object ID (or 0 if none)
    buf->WriteId(superclass_id_.value_or(0));

    // class loader object ID (or 0 if none)
    buf->WriteId(class_loader_id_.value_or(0));

    // signers object ID (0 for now)
    buf->WriteId(0);

    // protection domain object ID (0 for now)
    buf->WriteId(0);

    // reserved (two IDs)
    buf->WriteId(0);
    buf->WriteId(0);

    // instance size
    buf->WriteU4(instance_size_);

    // Constant pool - empty for now
    buf->WriteU2(0);

    buf->WriteU2(static_cast<uint16_t>(static_fields_.size()));
    for (const auto& field : static_fields_) {
      buf->WriteId(field.name_id);
      buf->WriteByte(field.type);
      // Value depends on the type
      WriteFieldValue(buf, field.type);
    }

    buf->WriteU2(static_cast<uint16_t>(instance_fields_.size()));
    for (const auto& field : instance_fields_) {
      buf->WriteId(field.name_id);
      buf->WriteByte(field.type);
    }
  }

 private:
  uint64_t class_name_string_id_;
  std::optional<uint64_t> superclass_id_;
  std::optional<uint64_t> class_loader_id_;
  uint32_t instance_size_;

  std::vector<FieldInfo> static_fields_;
  std::vector<FieldInfo> instance_fields_;

  // // Writes a field value based on its type
  [[maybe_unused]]
  static void WriteFieldValue(BigEndianBuffer* buf,
                              uint8_t type,
                              uint64_t value = 0) {
    switch (type) {
      case HPROF_PRIMITIVE_OBJECT:
        buf->WriteId(value);
        break;
      case HPROF_PRIMITIVE_BOOLEAN:
      case HPROF_PRIMITIVE_BYTE:
        buf->WriteByte(static_cast<uint8_t>(value));
        break;
      case HPROF_PRIMITIVE_CHAR:
      case HPROF_PRIMITIVE_SHORT:
        buf->WriteU2(static_cast<uint16_t>(value));
        break;
      case HPROF_PRIMITIVE_FLOAT:
      case HPROF_PRIMITIVE_INT:
        buf->WriteU4(static_cast<uint32_t>(value));
        break;
      case HPROF_PRIMITIVE_DOUBLE:
      case HPROF_PRIMITIVE_LONG:
        buf->WriteU8(value);
        break;
      default:
        PERFETTO_ELOG("Unknown field type: %d", type);
        buf->WriteU8(0);
        break;
    }
  }
};

// Object instance data
struct InstanceData {
  uint64_t class_id;
  size_t size;
  std::vector<uint8_t> field_values;
  std::vector<std::pair<uint64_t, uint64_t>>
      field_references;  // field_name_id, target_id
};

// Array data
struct ArrayData {
  uint64_t class_id;
  uint8_t element_type;
  std::vector<uint64_t> elements;       // For object arrays
  std::vector<uint8_t> primitive_data;  // For primitive arrays
};

// Root object information
struct RootInfo {
  uint8_t root_type;
  uint32_t thread_serial = 0;
  uint32_t frame_number = 0;
};

// Ingested data from a Java Heap Profile for a name, location pair.
class RawClassData {
 public:
  void AddClass(uint64_t id,
                std::optional<uint64_t> superclass_id,
                std::optional<uint64_t> classloader_id) {
    class_ids_.push_back({id, superclass_id, classloader_id});
  }

  // Transforms the raw data into one or more ClassData and adds them to the
  // parameter map.
  void ToClassData(std::unordered_map<uint64_t, ClassData>* id_to_class,
                   uint64_t class_name_string_id) const {
    for (const auto& cls : class_ids_) {
      ClassData class_data(class_name_string_id);

      if (cls.superclass_id) {
        class_data.SetSuperClass(*cls.superclass_id);
      }

      if (cls.classloader_id) {
        class_data.SetClassLoaderId(*cls.classloader_id);
      }

      // Set a default instance size - will be updated with actual size later
      class_data.SetInstanceSize(0);

      id_to_class->emplace(cls.id, std::move(class_data));
    }
  }

 private:
  struct ClassInfo {
    uint64_t id;
    std::optional<uint64_t> superclass_id;
    std::optional<uint64_t> classloader_id;
  };

  std::vector<ClassInfo> class_ids_;
};

// The Heap Dump data
class HeapDump {
 public:
  explicit HeapDump(trace_processor::TraceProcessor* tp,
                    uint64_t pid,
                    uint64_t ts)
      : tp_(tp), target_pid_(pid), target_ts_(ts) {}

  void Ingest() {
    IngestClasses();
    IngestFields();
    IngestObjects();
    IngestReferences();
  }

  void Write(HprofWriter* writer) {
    WriteHeader(writer);
    WriteStackTrace(writer);
    WriteStrings(writer);
    WriteLoadClass(writer);
    WriteHeapDump(writer);
  }

 private:
  trace_processor::TraceProcessor* tp_;
  uint64_t target_pid_;
  uint64_t target_ts_;

  // String IDs start from 1 as 0 appears to be reserved.
  uint64_t next_string_id_ = 1;
  // Strings to corresponding String ID
  std::unordered_map<std::string, uint64_t> string_to_id_;
  // Type ID to corresponding Class
  std::unordered_map<uint64_t, ClassData> id_to_class_;
  // Object ID to instance data
  std::unordered_map<uint64_t, InstanceData> instance_data_;
  // Object ID to array data
  std::unordered_map<uint64_t, ArrayData> array_data_;
  // Root object IDs with root info
  std::unordered_map<uint64_t, RootInfo> root_objects_;
  // Object ID to list of references (owner_id, field_name_id)
  std::unordered_map<uint64_t, std::vector<std::pair<uint64_t, uint64_t>>>
      references_;

  // Ingests and processes the class data from the heap dump.
  void IngestClasses() {
    // Query all classes for the specified pid and timestamp
    std::map<std::pair<uint64_t, std::string>, RawClassData> raw_classes;

    // TODO: Filter classes by upid and ts?
    auto it = tp_->ExecuteQuery(
        "SELECT c.id + 1 AS id, IFNULL(c.deobfuscated_name, c.name), "
        "c.superclass_id + 1 AS superclass_id, "
        "c.location, c.classloader_id "
        "FROM heap_graph_class c ");

    while (it.Next()) {
      uint64_t id = static_cast<uint64_t>(it.Get(0).AsLong());

      std::string dname;
      std::string raw_dname(it.Get(1).AsString());
      bool is_template_class =
          base::StartsWith(raw_dname, std::string("java.lang.Class<"));
      if (is_template_class) {
        dname = raw_dname.substr(16, raw_dname.size() - 17);
      } else {
        dname = raw_dname;
      }
      uint64_t name_id = IngestString(dname);
      auto raw_super_id = it.Get(2);
      std::optional<uint64_t> maybe_super_id =
          raw_super_id.is_null()
              ? std::nullopt
              : std::optional<uint64_t>(
                    static_cast<uint64_t>(raw_super_id.AsLong()));

      std::string location(it.Get(3).AsString());

      auto raw_classloader_id = it.Get(4);
      std::optional<uint64_t> maybe_classloader_id =
          raw_classloader_id.is_null()
              ? std::nullopt
              : std::optional<uint64_t>(
                    static_cast<uint64_t>(raw_classloader_id.AsLong()));

      auto raw_classes_it =
          raw_classes.emplace(std::make_pair(name_id, location), RawClassData())
              .first;
      raw_classes_it->second.AddClass(id, maybe_super_id,
                                      maybe_classloader_id);
    }

    for (const auto& raw : raw_classes) {
      auto class_name_string_id = raw.first.first;
      raw.second.ToClassData(&id_to_class_, class_name_string_id);
    }
  }

  // Ingest field information for classes
  // Ingest field information for classes, including static fields
  void IngestFields() {
    // Ingest instance fields
    auto instance_it = tp_->ExecuteQuery(
        "SELECT r.owner_id, r.field_name, r.field_type_name, r.owned_id "
        "FROM heap_graph_reference r "
        "JOIN heap_graph_object o ON o.id = r.owner_id "
        "WHERE o.upid = " +
        std::to_string(target_pid_) +
        " AND "
        "o.graph_sample_ts = " +
        std::to_string(target_ts_) +
        " "
        "GROUP BY r.owner_id, r.field_name, r.field_type_name, r.owned_id");

    // Ingest static fields
    auto static_it = tp_->ExecuteQuery(
        "SELECT c.id + 1 AS id, r.field_name, r.field_type_name, r.owned_id "
        "FROM heap_graph_class c "
        "JOIN heap_graph_object o ON o.type_id = c.id + 1"
        "JOIN heap_graph_reference r ON r.owner_id = o.id "
        "WHERE o.upid = " +
        std::to_string(target_pid_) +
        " AND "
        "o.graph_sample_ts = " +
        std::to_string(target_ts_) +
        " AND "
        "o.root_type = 'ROOT_STICKY_CLASS' "
        "GROUP BY c.id, r.field_name, r.field_type_name, r.owned_id");

    // Maps for field names to avoid duplicates
    std::map<std::pair<uint64_t, std::string>, uint64_t> class_fields;

    // Process instance fields
    while (instance_it.Next()) {
      uint64_t owner_id = static_cast<uint64_t>(instance_it.Get(0).AsLong());
      const auto& value1 = instance_it.Get(1);
      const auto& value2 = instance_it.Get(2);
      if (value1.is_null() || value2.is_null()) {
        continue;
      }
      std::string field_name = value1.AsString();
      std::string field_type = value2.AsString();
      auto owned_id = instance_it.Get(3);

      // Get class ID from owner object
      auto class_query = tp_->ExecuteQuery(
          "SELECT type_id FROM heap_graph_object "
          "WHERE id = " +
          std::to_string(owner_id));
      if (!class_query.Next())
        continue;
      uint64_t class_id = static_cast<uint64_t>(class_query.Get(0).AsLong());
      // Skip if this class isn't in our map
      if (id_to_class_.find(class_id) == id_to_class_.end())
        continue;
      // Determine field type
      uint8_t type_code = HPROF_PRIMITIVE_OBJECT;
      if (field_type == "boolean")
        type_code = HPROF_PRIMITIVE_BOOLEAN;
      else if (field_type == "char")
        type_code = HPROF_PRIMITIVE_CHAR;
      else if (field_type == "float")
        type_code = HPROF_PRIMITIVE_FLOAT;
      else if (field_type == "double")
        type_code = HPROF_PRIMITIVE_DOUBLE;
      else if (field_type == "byte")
        type_code = HPROF_PRIMITIVE_BYTE;
      else if (field_type == "short")
        type_code = HPROF_PRIMITIVE_SHORT;
      else if (field_type == "int")
        type_code = HPROF_PRIMITIVE_INT;
      else if (field_type == "long")
        type_code = HPROF_PRIMITIVE_LONG;
      uint64_t field_name_id = IngestString(field_name);
      // Add field to class definition
      auto field_key = std::make_pair(class_id, field_name);
      if (class_fields.find(field_key) == class_fields.end()) {
        class_fields[field_key] = field_name_id;
        id_to_class_[class_id].AddInstanceField(field_name_id, type_code);
      }
      // Store references for later
      if (!owned_id.is_null()) {
        uint64_t target_id = static_cast<uint64_t>(owned_id.AsLong());
        references_[target_id].push_back({owner_id, field_name_id});
      }
    }

    // Process static fields
    while (static_it.Next()) {
      uint64_t class_id = static_cast<uint64_t>(static_it.Get(0).AsLong());
      const auto& value1 = static_it.Get(1);
      const auto& value2 = static_it.Get(2);

      if (value1.is_null() || value2.is_null()) {
        continue;
      }

      std::string field_name = value1.AsString();
      std::string field_type = value2.AsString();
      auto owned_id = static_it.Get(3);

      // Skip if this class isn't in our map
      if (id_to_class_.find(class_id) == id_to_class_.end())
        continue;

      // Determine field type
      uint8_t type_code = HPROF_PRIMITIVE_OBJECT;
      if (field_type == "boolean")
        type_code = HPROF_PRIMITIVE_BOOLEAN;
      else if (field_type == "char")
        type_code = HPROF_PRIMITIVE_CHAR;
      else if (field_type == "float")
        type_code = HPROF_PRIMITIVE_FLOAT;
      else if (field_type == "double")
        type_code = HPROF_PRIMITIVE_DOUBLE;
      else if (field_type == "byte")
        type_code = HPROF_PRIMITIVE_BYTE;
      else if (field_type == "short")
        type_code = HPROF_PRIMITIVE_SHORT;
      else if (field_type == "int")
        type_code = HPROF_PRIMITIVE_INT;
      else if (field_type == "long")
        type_code = HPROF_PRIMITIVE_LONG;
      uint64_t field_name_id = IngestString(field_name);
      // Add field to class definition
      auto field_key = std::make_pair(class_id, field_name);
      if (class_fields.find(field_key) == class_fields.end()) {
        class_fields[field_key] = field_name_id;
        id_to_class_[class_id].AddStaticField(field_name_id, type_code);
      }
      // Store references for later
      if (!owned_id.is_null()) {
        uint64_t target_id = static_cast<uint64_t>(owned_id.AsLong());
        references_[target_id].push_back(
            {class_id,
             field_name_id});  // Static fields reference from the class itself
      }
    }
  }

  // Ingest object instances
  void IngestObjects() {
    auto it = tp_->ExecuteQuery(
        "SELECT id, type_id, self_size, root_type "
        "FROM heap_graph_object "
        "WHERE upid = " +
        std::to_string(target_pid_) +
        " AND "
        "graph_sample_ts = " +
        std::to_string(target_ts_));

    while (it.Next()) {
      uint64_t obj_id = static_cast<uint64_t>(it.Get(0).AsLong());
      uint64_t type_id = static_cast<uint64_t>(it.Get(1).AsLong());
      int64_t self_size = it.Get(2).AsLong();
      auto root_type = it.Get(3);

      // Check if this is a root object
      if (!root_type.is_null()) {
        RootInfo info;
        std::string root_type_str = root_type.AsString();

        // Determine root type
        if (root_type_str == "ROOT_JNI_GLOBAL")
          info.root_type = HPROF_GC_ROOT_JNI_GLOBAL;
        else if (root_type_str == "ROOT_JNI_LOCAL")
          info.root_type = HPROF_GC_ROOT_JNI_LOCAL;
        else if (root_type_str == "ROOT_JAVA_FRAME")
          info.root_type = HPROF_GC_ROOT_JAVA_FRAME;
        else if (root_type_str == "ROOT_NATIVE_STACK")
          info.root_type = HPROF_GC_ROOT_NATIVE_STACK;
        else if (root_type_str == "ROOT_STICKY_CLASS")
          info.root_type = HPROF_GC_ROOT_STICKY_CLASS;
        else if (root_type_str == "ROOT_THREAD_BLOCK")
          info.root_type = HPROF_GC_ROOT_THREAD_BLOCK;
        else if (root_type_str == "ROOT_MONITOR_USED")
          info.root_type = HPROF_GC_ROOT_MONITOR_USED;
        else if (root_type_str == "ROOT_THREAD_OBJECT")
          info.root_type = HPROF_GC_ROOT_THREAD_OBJ;
        else
          continue;  // Unknown root type

        root_objects_[obj_id] = info;
      }

      // Get class info and kind
      auto class_query = tp_->ExecuteQuery(
          "SELECT kind FROM heap_graph_class "
          "WHERE id = 1 + " +
          std::to_string(type_id));

      if (!class_query.Next())
        continue;

      std::string kind = class_query.Get(0).AsString();

      // Based on the kind, store as instance or array
      if (kind == "array") {
        ArrayData array;
        array.class_id = type_id;

        // Determine if it's a primitive or object array
        if (id_to_class_.find(type_id) != id_to_class_.end()) {
          auto class_name_id = id_to_class_[type_id].GetClassNameId();
          auto name_it =
              std::find_if(string_to_id_.begin(), string_to_id_.end(),
                           [class_name_id](const auto& pair) {
                             return pair.second == class_name_id;
                           });

          if (name_it != string_to_id_.end()) {
            std::string class_name = name_it->first;

            // Determine array element type from class name
            if (class_name == "boolean[]")
              array.element_type = HPROF_PRIMITIVE_BOOLEAN;
            else if (class_name == "char[]")
              array.element_type = HPROF_PRIMITIVE_CHAR;
            else if (class_name == "float[]")
              array.element_type = HPROF_PRIMITIVE_FLOAT;
            else if (class_name == "double[]")
              array.element_type = HPROF_PRIMITIVE_DOUBLE;
            else if (class_name == "byte[]")
              array.element_type = HPROF_PRIMITIVE_BYTE;
            else if (class_name == "short[]")
              array.element_type = HPROF_PRIMITIVE_SHORT;
            else if (class_name == "int[]")
              array.element_type = HPROF_PRIMITIVE_INT;
            else if (class_name == "long[]")
              array.element_type = HPROF_PRIMITIVE_LONG;
            else
              array.element_type = HPROF_PRIMITIVE_OBJECT;
          } else {
            array.element_type = HPROF_PRIMITIVE_OBJECT;
          }
        } else {
          array.element_type = HPROF_PRIMITIVE_OBJECT;
        }

        array_data_[obj_id] = array;
      } else {
        // Regular instance
        InstanceData instance;
        instance.class_id = type_id;
        instance.size = static_cast<size_t>(self_size);

        // Create empty field values, will be populated during reference
        // resolution
        instance.field_values.resize(static_cast<size_t>(self_size), 0);

        instance_data_[obj_id] = instance;

        // Update class instance size
        if (id_to_class_.find(type_id) != id_to_class_.end()) {
          id_to_class_[type_id].SetInstanceSize(
              static_cast<uint32_t>(self_size));
        }
      }
    }
  }

  // Process references to build complete object graphs
  void IngestReferences() {
    auto it = tp_->ExecuteQuery(
        "SELECT r.owner_id, r.owned_id, r.field_name, r.array_index, "
        "r.field_type_name "
        "FROM heap_graph_reference r "
        "JOIN heap_graph_object o ON o.id = r.owner_id "
        "WHERE o.upid = " +
        std::to_string(target_pid_) +
        " AND "
        "o.graph_sample_ts = " +
        std::to_string(target_ts_));

    while (it.Next()) {
      if (it.Get(0).is_null() || it.Get(1).is_null()) {
        continue;
      }

      uint64_t owner_id = static_cast<uint64_t>(it.Get(0).AsLong());
      uint64_t owned_id = static_cast<uint64_t>(it.Get(1).AsLong());

      // Skip self-references
      if (owner_id == owned_id)
        continue;

      // Handle array elements
      if (array_data_.find(owner_id) != array_data_.end()) {
        ArrayData& array = array_data_[owner_id];

        // Check if this is an array index reference (not null)
        if (!it.Get(3).is_null()) {
          size_t array_index = static_cast<size_t>(it.Get(3).AsLong());

          if (array.element_type == HPROF_PRIMITIVE_OBJECT) {
            // Object array - make sure the elements vector is large enough
            if (array.elements.size() <= array_index) {
              array.elements.resize(array_index + 1, 0);
            }
            // Store the reference at the correct index
            array.elements[array_index] = owned_id;
          }
        } else {
          // Add to end if no index is specified
          if (array.element_type == HPROF_PRIMITIVE_OBJECT) {
            array.elements.push_back(owned_id);
          }
        }
      }
      // Handle instance fields
      else if (instance_data_.find(owner_id) != instance_data_.end()) {
        InstanceData& instance = instance_data_[owner_id];

        std::string field_name;
        if (!it.Get(2).is_null()) {
          field_name = it.Get(2).AsString();
        } else {
          // Generate a default field name if none is provided
          field_name =
              "field_" + std::to_string(instance.field_references.size());
        }

        // Store the reference with field name
        uint64_t field_name_id = IngestString(field_name);
        instance.field_references.push_back({field_name_id, owned_id});

        // Add to global references map for back-references
        references_[owned_id].push_back({owner_id, field_name_id});
      }
    }

    // Process reference arrays to ensure they are properly ordered
    for (auto& array_entry : array_data_) {
      ArrayData& array = array_entry.second;
      if (array.element_type == HPROF_PRIMITIVE_OBJECT) {
        // Remove empty/null references
        array.elements.erase(
            std::remove(array.elements.begin(), array.elements.end(), 0),
            array.elements.end());

        // Make sure we have valid elements
        for (auto ait = array.elements.begin(); ait != array.elements.end();) {
          uint64_t element_id = *ait;
          if (instance_data_.find(element_id) == instance_data_.end() &&
              array_data_.find(element_id) == array_data_.end()) {
            // Element doesn't exist, replace waith null
            *ait = 0;
          }
          ++ait;
        }
      }
    }
  }

  size_t CalculateFieldOffset(const std::vector<FieldInfo>& fields,
                              size_t field_index) {
    size_t offset = 0;

    // Sum the sizes of all fields before the target field
    for (size_t i = 0; i < field_index; i++) {
      offset += GetPrimitiveTypeSize(fields[i].type);
    }

    return offset;
  }

  // Find a field by name ID and get its offset
  std::optional<size_t> FindFieldOffsetByNameId(
      const std::vector<FieldInfo>& fields,
      uint64_t field_name_id) {
    for (size_t i = 0; i < fields.size(); i++) {
      if (fields[i].name_id == field_name_id) {
        return CalculateFieldOffset(fields, i);
      }
    }

    return std::nullopt;
  }

  void WriteInstanceDumps(BigEndianBuffer* heap_dump_buf) {
    for (const auto& instance_entry : instance_data_) {
      uint64_t obj_id = instance_entry.first;
      const InstanceData& instance = instance_entry.second;

      // Skip instances with invalid class IDs
      if (id_to_class_.find(instance.class_id) == id_to_class_.end()) {
        // PERFETTO_LOG("Skipping instance %llu with invalid class ID %llu",
        //              static_cast<unsigned long long>(obj_id),
        //              static_cast<unsigned long long>(instance.class_id));
        continue;
      }

      heap_dump_buf->WriteByte(HPROF_GC_INSTANCE_DUMP);
      heap_dump_buf->WriteId(obj_id);
      heap_dump_buf->WriteU4(kStackTraceSerialNumber);
      heap_dump_buf->WriteId(instance.class_id);

      // Find the class to get field information
      auto class_it = id_to_class_.find(instance.class_id);
      if (class_it == id_to_class_.end()) {
        // Class not found, write empty content length
        heap_dump_buf->WriteU4(0);
        continue;
      }

      const ClassData& class_data = class_it->second;
      uint32_t instance_size = class_data.GetInstanceSize();

      // Write the content size
      heap_dump_buf->WriteU4(instance_size);

      // Get all fields from class hierarchy in correct order
      std::vector<FieldInfo> all_fields =
          GetAllFieldsForClass(instance.class_id);

      // Create a buffer for field values
      std::vector<uint8_t> field_data(instance_size, 0);

      // Process reference fields - this is the key part we need to fix
      for (const auto& ref : instance.field_references) {
        uint64_t field_name_id = ref.first;
        uint64_t target_id = ref.second;

        // Find the field offset
        auto offset_opt = FindFieldOffsetByNameId(all_fields, field_name_id);
        if (offset_opt) {
          size_t offset = *offset_opt;

          // Ensure we don't write past the buffer end
          if (offset + kIdSz <= field_data.size()) {
            // Convert to big-endian and write the target ID
            uint64_t be_target_id = base::HostToBE64(target_id);
            memcpy(field_data.data() + offset, &be_target_id, kIdSz);
          }
        }
      }

      // Write the field data
      if (!field_data.empty()) {
        heap_dump_buf->Write(reinterpret_cast<const char*>(field_data.data()),
                             static_cast<uint32_t>(field_data.size()));
      }
    }
  }

  std::vector<FieldInfo> GetAllFieldsForClass(uint64_t class_id) {
    std::vector<std::vector<FieldInfo>> hierarchy_fields;

    // Start with the current class
    uint64_t current_class_id = class_id;

    // Track visited classes to prevent infinite loops with circular inheritance
    std::unordered_set<uint64_t> visited;

    // Traverse up the class hierarchy
    while (current_class_id != 0 &&
           visited.find(current_class_id) == visited.end()) {
      visited.insert(current_class_id);
      auto it = id_to_class_.find(current_class_id);
      if (it == id_to_class_.end()) {
        break;  // Class not found
      }

      const ClassData& class_data = it->second;

      // Add instance fields from this class
      hierarchy_fields.push_back(class_data.GetInstanceFields());

      // Move to superclass
      if (!class_data.GetSuperClassId()) {
        break;
      }
      current_class_id = *(class_data.GetSuperClassId());
    }

    // Now combine all fields, starting from the base class (reverse order)
    std::vector<FieldInfo> all_fields;
    for (auto it = hierarchy_fields.rbegin(); it != hierarchy_fields.rend();
         ++it) {
      all_fields.insert(all_fields.end(), it->begin(), it->end());
    }

    return all_fields;
  }

  void WriteHeapDump(HprofWriter* writer) {
    // Start the heap dump segment
    BigEndianBuffer heap_dump_buf;

    // Write GC roots
    WriteRoots(&heap_dump_buf);

    // Write class dumps
    for (const auto& class_entry : id_to_class_) {
      uint64_t class_id = class_entry.first;
      const ClassData& class_data = class_entry.second;

      class_data.WriteClassDumpData(&heap_dump_buf, class_id);
    }

    // Write instance dumps with our improved method
    WriteInstanceDumps(&heap_dump_buf);

    // Write array dumps with proper handling of both object and primitive
    // arrays
    WriteArrayDumps(&heap_dump_buf);

    writer->WriteRecord(
        HPROF_HEAP_DUMP, [&heap_dump_buf](BigEndianBuffer* buf) {
          // Copy the entire heap dump buffer data
          if (heap_dump_buf.written() > 0) {
            buf->Write(heap_dump_buf.data(),
                       static_cast<uint32_t>(heap_dump_buf.written()));
          }
        });

    // Write heap dump end marker
    writer->WriteRecord(HPROF_HEAP_DUMP_END,
                        []([[maybe_unused]] BigEndianBuffer* buf) {
                          // Empty content for HEAP_DUMP_END
                        });
  }

  void WriteArrayDumps(BigEndianBuffer* heap_dump_buf) {
    for (const auto& array_entry : array_data_) {
      uint64_t obj_id = array_entry.first;
      const ArrayData& array = array_entry.second;

      if (array.element_type == HPROF_PRIMITIVE_OBJECT) {
        // Object array
        heap_dump_buf->WriteByte(HPROF_GC_OBJ_ARRAY_DUMP);
        heap_dump_buf->WriteId(obj_id);
        heap_dump_buf->WriteU4(kStackTraceSerialNumber);
        heap_dump_buf->WriteU4(static_cast<uint32_t>(array.elements.size()));

        // The class ID should be the array class, not the element class
        heap_dump_buf->WriteId(array.class_id);

        // Write array elements
        for (uint64_t element_id : array.elements) {
          heap_dump_buf->WriteId(element_id);
        }
      } else {
        // Primitive array
        heap_dump_buf->WriteByte(HPROF_GC_PRIM_ARRAY_DUMP);
        heap_dump_buf->WriteId(obj_id);
        heap_dump_buf->WriteU4(kStackTraceSerialNumber);

        // Calculate element count
        uint32_t element_size = GetPrimitiveTypeSize(array.element_type);
        uint32_t element_count = 0;

        if (element_size > 0 && !array.primitive_data.empty()) {
          element_count =
              static_cast<uint32_t>(array.primitive_data.size() / element_size);
        } else {
          // For empty arrays, still write a valid count
          element_count = 0;
        }

        heap_dump_buf->WriteU4(element_count);
        heap_dump_buf->WriteByte(array.element_type);

        // Write primitive array data
        if (!array.primitive_data.empty()) {
          heap_dump_buf->Write(
              reinterpret_cast<const char*>(array.primitive_data.data()),
              static_cast<uint32_t>(array.primitive_data.size()));
        }
      }
    }
  }

  // 7. Extract the root writing logic to a separate method
  void WriteRoots(BigEndianBuffer* heap_dump_buf) {
    for (const auto& root_entry : root_objects_) {
      uint64_t obj_id = root_entry.first;
      const RootInfo& root_info = root_entry.second;

      // Skip root objects that don't exist in our instance or array maps
      if (instance_data_.find(obj_id) == instance_data_.end() &&
          array_data_.find(obj_id) == array_data_.end() &&
          id_to_class_.find(obj_id) == id_to_class_.end()) {
        continue;
      }

      switch (root_info.root_type) {
        PERFETTO_LOG("Write root: %d", root_info.root_type);
        case HPROF_GC_ROOT_JNI_GLOBAL:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_JNI_GLOBAL);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteId(0);  // JNI global ref ID
          break;

        case HPROF_GC_ROOT_JNI_LOCAL:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_JNI_LOCAL);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteU4(root_info.thread_serial);  // Thread serial
          heap_dump_buf->WriteU4(root_info.frame_number);   // Frame number
          break;

        case HPROF_GC_ROOT_JAVA_FRAME:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_JAVA_FRAME);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteU4(root_info.thread_serial);  // Thread serial
          heap_dump_buf->WriteU4(root_info.frame_number);   // Frame number
          break;

        case HPROF_GC_ROOT_NATIVE_STACK:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_NATIVE_STACK);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteU4(root_info.thread_serial);  // Thread serial
          break;

        case HPROF_GC_ROOT_STICKY_CLASS:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_STICKY_CLASS);
          heap_dump_buf->WriteId(obj_id);
          break;

        case HPROF_GC_ROOT_THREAD_BLOCK:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_THREAD_BLOCK);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteU4(root_info.thread_serial);  // Thread serial
          break;

        case HPROF_GC_ROOT_MONITOR_USED:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_MONITOR_USED);
          heap_dump_buf->WriteId(obj_id);
          break;

        case HPROF_GC_ROOT_THREAD_OBJ:
          heap_dump_buf->WriteByte(HPROF_GC_ROOT_THREAD_OBJ);
          heap_dump_buf->WriteId(obj_id);
          heap_dump_buf->WriteU4(root_info.thread_serial);  // Thread serial
          heap_dump_buf->WriteU4(0);  // Stack trace serial
          break;
      }
    }
  }

  // Writes all string records
  void WriteStrings(HprofWriter* writer) {
    for (const auto& string_entry : string_to_id_) {
      const std::string& str = string_entry.first;
      uint64_t id = string_entry.second;

      writer->WriteRecord(HPROF_UTF8, [&str, id](BigEndianBuffer* buf) {
        buf->WriteId(id);
        const char* data = str.data();
        buf->Write(data, static_cast<uint32_t>(str.size()));
      });
    }
  }

  // Writes all load class records
  void WriteLoadClass(HprofWriter* writer) {
    uint32_t class_serial = 1;
    for (const auto& class_entry : id_to_class_) {
      uint64_t class_id = class_entry.first;
      const ClassData& class_data = class_entry.second;

      class_data.WriteHprofLoadClass(writer, class_id, class_serial++);
    }
  }

  // Write the stack trace record
  void WriteStackTrace(HprofWriter* writer) {
    writer->WriteRecord(HPROF_STACK_TRACE, [](BigEndianBuffer* buf) {
      buf->WriteU4(kStackTraceSerialNumber);  // Serial number
      buf->WriteU4(0);                        // Thread serial number
      buf->WriteU4(0);                        // Number of frames
    });
  }

  void WriteHeader(HprofWriter* writer) {
    BigEndianBuffer header;
    header.Write(kHeader, sizeof(kHeader));
    // Identifier size
    header.WriteU4(kIdSz);
    // walltime high (unused)
    header.WriteU4(0);
    // walltime low (unused)
    header.WriteU4(0);
    writer->WriteBuffer(header);
  }

  // Add a string to the string table and return its ID
  uint64_t IngestString(const std::string& str) {
    auto it = string_to_id_.find(str);
    if (it != string_to_id_.end()) {
      return it->second;
    }

    uint64_t id = next_string_id_++;
    string_to_id_[str] = id;
    return id;
  }
};

}  // namespace

int TraceToHprof(std::istream* input,
                 std::ostream* output,
                 uint64_t pid,
                 std::vector<uint64_t> timestamps) {
  // TODO: Simplify this for cmdline users. For example, if there is a single
  // heap graph, use this, and only fail when there is ambiguity.
  if (pid == 0) {
    PERFETTO_ELOG("Must specify pid");
    return -1;
  }
  if (timestamps.size() != 1) {
    PERFETTO_ELOG("Must specify single timestamp");
    return -1;
  }
  trace_processor::Config config;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);
  if (!ReadTraceUnfinalized(tp.get(), input))
    return false;
  if (auto status = tp->NotifyEndOfFile(); !status.ok()) {
    return false;
  }
  return TraceToHprof(tp.get(), output, pid, timestamps[0]);
}

int TraceToHprof(trace_processor::TraceProcessor* tp,
                 std::ostream* output,
                 [[maybe_unused]] uint64_t pid,
                 [[maybe_unused]] uint64_t ts) {
  // Create the writer
  HprofWriter writer(output);

  // Create and process the heap dump
  HeapDump heap_dump(tp, pid, ts);
  heap_dump.Ingest();
  heap_dump.Write(&writer);

  return 0;
}

}  // namespace trace_to_text
}  // namespace perfetto
