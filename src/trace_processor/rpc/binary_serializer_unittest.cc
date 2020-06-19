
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

#include "src/trace_processor/rpc/binary_serializer.h"

#include <deque>
#include <ostream>
#include <random>
#include <string>
#include <vector>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "test/gtest_and_gmock.h"

using ::testing::ElementsAre;

namespace perfetto {
namespace trace_processor {

// For ASSERT_THAT(ElementsAre(...))
inline bool operator==(const SqlValue& a, const SqlValue& b) {
  if (a.type != b.type)
    return false;
  if (a.type == SqlValue::kString)
    return strcmp(a.string_value, b.string_value) == 0;
  if (a.type == SqlValue::kBytes) {
    if (a.bytes_count != b.bytes_count)
      return false;
    return memcmp(a.bytes_value, b.bytes_value, a.bytes_count) == 0;
  }
  return a.long_value == b.long_value;
}

inline std::ostream& operator<<(std::ostream& stream, const SqlValue& v) {
  stream << "SqlValue{";
  switch (v.type) {
    case SqlValue::kString:
      return stream << "\"" << v.string_value << "\"}";
    case SqlValue::kBytes:
      return stream << "Bytes[" << v.bytes_count << "]:"
                    << base::ToHex(reinterpret_cast<const char*>(v.bytes_value),
                                   v.bytes_count)
                    << "}";
    case SqlValue::kLong:
      return stream << "Long " << v.long_value << "}";
    case SqlValue::kDouble:
      return stream << "Double " << v.double_value << "}";
    case SqlValue::kNull:
      return stream << "NULL}";
  }
}

namespace {

template <size_t alignment>
const uint8_t* AlignUp(const uint8_t* ptr) {
  static_assert((alignment & (alignment - 1)) == 0, "alignment must be a pow2");
  return reinterpret_cast<const uint8_t*>(
      (reinterpret_cast<uintptr_t>(ptr) + alignment - 1) & ~(alignment - 1));
}

template <typename T>
T ReadAndFwd(const uint8_t*& ptr) {
  ptr = AlignUp<sizeof(T)>(ptr);
  T res;
  memcpy(&res, ptr, sizeof(res));
  ptr += sizeof(res);
  return res;
}

void RunQueryChecked(TraceProcessor* tp, const std::string& query) {
  auto iter = tp->ExecuteQuery(query);
  iter.Next();
  ASSERT_TRUE(iter.Status().ok()) << iter.Status().message();
}

// Implements a minimal deserializer for BinarySerializer.
class TestDeserializer {
 public:
  void Deserialize(BinarySerializer*);
  void DeserializeBuffer(const uint8_t* start, size_t size);
  void DeserializeDataSection(const uint8_t* start, size_t size);

  bool eof_reached = false;
  std::vector<std::string> columns;
  std::vector<SqlValue> cells;

 private:
  std::vector<std::unique_ptr<char[]>> copied_buf_;
};

void TestDeserializer::Deserialize(BinarySerializer* serializer) {
  static constexpr size_t kBufSize = 1024 * 1024 * 32;
  std::unique_ptr<uint8_t[]> buf(new uint8_t[kBufSize]);
  for (;;) {
    size_t res = serializer->Serialize(buf.get(), kBufSize);
    PERFETTO_LOG("Ser: %zu", res); // DNS
    ASSERT_GT(res, 0u);
    DeserializeBuffer(buf.get(), res);
    if (eof_reached)
      break;
  }
}

void TestDeserializer::DeserializeBuffer(const uint8_t* start, size_t size) {
  const uint8_t* ptr = start;
  const uint8_t* end = start + size;

  while (ptr < end) {
    uint32_t section_hdr;
    memcpy(&section_hdr, ptr, sizeof(section_hdr));
    ptr += sizeof(section_hdr);
    uint8_t section_tag = section_hdr >> 24u;
    uint32_t section_size = section_hdr & 0x00FFFFFF;
    const uint8_t* next_section = AlignUp<4>(ptr + section_size);
    EXPECT_FALSE(eof_reached);
    switch (section_tag) {
      case BinarySerializer::kSectionColNames: {
        std::string all_cols(reinterpret_cast<const char*>(ptr), section_size);
        std::string delim("\0", 1);
        all_cols = base::StripSuffix(all_cols, delim);
        auto cols = base::SplitString(all_cols, delim);
        columns.insert(columns.end(), cols.begin(), cols.end());
        break;
      }
      case BinarySerializer::kSectionCellBatch: {
        DeserializeDataSection(ptr, section_size);
        break;
      }
      case BinarySerializer::kSectionEOF: {
        eof_reached = true;
        break;
      }
      default:
        FAIL() << "Unexpected section " << section_tag;
    }

    ptr = next_section;
  }
}

void TestDeserializer::DeserializeDataSection(const uint8_t* start,
                                              size_t buf_size) {
  const uint8_t* ptr = start;
  const uint8_t* end = start + buf_size;

  const uint8_t* types_begin = nullptr;
  const uint8_t* types_end = nullptr;
  const uint8_t* bin_payload_begin = nullptr;
  const uint8_t* bin_payload_end = nullptr;
  const char* str_payload_begin = nullptr;
  const char* str_payload_end = nullptr;

  while (ptr < end) {
    ASSERT_EQ(reinterpret_cast<uintptr_t>(ptr) % 4, 0u);
    uint32_t tag_and_size;
    memcpy(&tag_and_size, ptr, sizeof(tag_and_size));
    ptr += sizeof(tag_and_size);
    uint8_t tag = tag_and_size >> 24u;
    uint32_t size = tag_and_size & 0x00FFFFFF;
    const uint8_t* next_subsection = AlignUp<4>(ptr + size);
    switch (tag) {
      case BinarySerializer::kSubSectionCellTypes:
        types_begin = ptr;
        types_end = ptr + size;
        break;

      case BinarySerializer::kSubSectionBinPayload:
        bin_payload_begin = ptr;
        bin_payload_end = ptr + size;
        break;

      case BinarySerializer::kSubSectionStrPayload:
        str_payload_begin = reinterpret_cast<const char*>(ptr);
        str_payload_end = str_payload_begin + size;
        break;

      default:
        FAIL() << "Unexpected sub-section " << tag;
    }
    ptr = next_subsection;
  }

  ASSERT_NE(types_begin, nullptr);
  ASSERT_NE(types_end, nullptr);
  ASSERT_NE(bin_payload_begin, nullptr);
  ASSERT_NE(bin_payload_end, nullptr);
  ASSERT_NE(str_payload_begin, nullptr);
  ASSERT_NE(str_payload_end, nullptr);
  ASSERT_GT(types_end, types_begin);
  ASSERT_GE(str_payload_end, str_payload_begin);

  auto* bin_payload = bin_payload_begin;
  auto* str_payload = str_payload_begin;
  uint32_t num_cells = 0;
  for (auto* cell_type = types_begin; cell_type < types_end; cell_type++) {
    ASSERT_LE(bin_payload, bin_payload_end);
    ASSERT_LE(str_payload, str_payload_end);
    switch (*cell_type) {
      case BinarySerializer::kCellTypeEof: {
        cell_type = types_end;  // breaks the for-loop.
        num_cells--;
        break;
      }
      case BinarySerializer::kCellTypeNull:
        cells.emplace_back(SqlValue());
        break;
      case BinarySerializer::kCellTypeInt8:
        cells.emplace_back(SqlValue::Long(ReadAndFwd<int8_t>(bin_payload)));
        break;
      case BinarySerializer::kCellTypeInt16:
        cells.emplace_back(SqlValue::Long(ReadAndFwd<int16_t>(bin_payload)));
        break;
      case BinarySerializer::kCellTypeInt32:
        cells.emplace_back(SqlValue::Long(ReadAndFwd<int32_t>(bin_payload)));
        break;
      case BinarySerializer::kCellTypeInt64:
        cells.emplace_back(SqlValue::Long(ReadAndFwd<int64_t>(bin_payload)));
        break;
      case BinarySerializer::kCellTypeDouble:
        cells.emplace_back(SqlValue::Double(ReadAndFwd<double>(bin_payload)));
        break;
      case BinarySerializer::kCellTypeBytes: {
        uint32_t blob_size;
        memcpy(&blob_size, bin_payload, sizeof(blob_size));
        bin_payload += sizeof(blob_size);
        copied_buf_.emplace_back(new char[blob_size ]);
        memcpy(copied_buf_.back().get(), bin_payload, blob_size);
        bin_payload += blob_size;
        cells.emplace_back(
            SqlValue::Bytes(copied_buf_.back().get(), blob_size));
        break;
      }
      case BinarySerializer::kCellTypeString: {
        size_t str_len_with_nul = strlen(str_payload) + 1;
        copied_buf_.emplace_back(new char[str_len_with_nul]);
        memcpy(copied_buf_.back().get(), str_payload, str_len_with_nul);
        cells.emplace_back(SqlValue::String(copied_buf_.back().get()));
        str_payload += str_len_with_nul;
        break;
      }
      default:
        FAIL() << "Unrecognized cell header: " << *cell_type;
    }
  }
}

TEST(BinarySerializerTest, ShortBatch) {
  auto tp = TraceProcessor::CreateInstance(trace_processor::Config());

  auto iter = tp->ExecuteQuery(
      "select 1 as i8, 128 as i16, 100000 as i32, 42001001001 as i64, 1e9 as "
      "f64, 'a_string' as str, cast('a_blob' as blob) as blb");
  BinarySerializer ser(std::move(iter));
  TestDeserializer deser;
  deser.Deserialize(&ser);

  EXPECT_THAT(deser.columns,
              ElementsAre("i8", "i16", "i32", "i64", "f64", "str", "blb"));
  EXPECT_THAT(deser.cells,
              ElementsAre(SqlValue::Long(1), SqlValue::Long(128),
                          SqlValue::Long(100000), SqlValue::Long(42001001001),
                          SqlValue::Double(1e9), SqlValue::String("a_string"),
                          SqlValue::Bytes("a_blob", 6)));
}

TEST(BinarySerializerTest, LongBatch) {
  auto tp = TraceProcessor::CreateInstance(trace_processor::Config());

  RunQueryChecked(tp.get(), "create virtual table win using window;");
  RunQueryChecked(tp.get(),
                  "update win set window_start=0, window_dur=8192, quantum=1 "
                  "where rowid = 0");

  auto iter = tp->ExecuteQuery(
      "select 'x' as x, ts, dur * 1.0 as dur, quantum_ts from win");
  BinarySerializer ser(std::move(iter));

  TestDeserializer deser;
  deser.Deserialize(&ser);

  ASSERT_THAT(deser.columns, ElementsAre("x", "ts", "dur", "quantum_ts"));
  ASSERT_EQ(deser.cells.size(), 4 * 8192u);
  for (uint32_t row = 0; row < 1024; row++) {
    uint32_t cell = row * 4;
    ASSERT_EQ(deser.cells[cell].type, SqlValue::kString);
    ASSERT_STREQ(deser.cells[cell].string_value, "x");

    ASSERT_EQ(deser.cells[cell + 1].type, SqlValue::kLong);
    ASSERT_EQ(deser.cells[cell + 1].long_value, row);

    ASSERT_EQ(deser.cells[cell + 2].type, SqlValue::kDouble);
    ASSERT_EQ(deser.cells[cell + 2].double_value, 1.0);

    ASSERT_EQ(deser.cells[cell + 3].type, SqlValue::kLong);
    ASSERT_EQ(deser.cells[cell + 3].long_value, row);
  }
}

TEST(BinarySerializerTest, BatchSaturatingBinaryPayload) {
  auto tp = TraceProcessor::CreateInstance(trace_processor::Config());

  RunQueryChecked(tp.get(), "create virtual table win using window;");
  RunQueryChecked(tp.get(),
                  "update win set window_start=0, window_dur=1024, quantum=1 "
                  "where rowid = 0");
  auto iter = tp->ExecuteQuery(
      "select 'x' as x, ts, dur * 1.0 as dur, quantum_ts from win");
  BinarySerializer ser(std::move(iter));
  ser.set_batch_size_for_testing(1024, 32);

  TestDeserializer deser;
  deser.Deserialize(&ser);

  ASSERT_THAT(deser.columns, ElementsAre("x", "ts", "dur", "quantum_ts"));
  ASSERT_EQ(deser.cells.size(), 1024 * 4u);
}

TEST(BinarySerializerTest, BatchSaturatingNumCells) {
  auto tp = TraceProcessor::CreateInstance(trace_processor::Config());

  RunQueryChecked(tp.get(), "create virtual table win using window;");
  RunQueryChecked(tp.get(),
                  "update win set window_start=0, window_dur=4, quantum=1 "
                  "where rowid = 0");
  auto iter = tp->ExecuteQuery(
      "select 'x' as x, ts, dur * 1.0 as dur, quantum_ts from win");
  BinarySerializer ser(std::move(iter));
  ser.set_batch_size_for_testing(16, 4096);

  TestDeserializer deser;
  deser.Deserialize(&ser);

  ASSERT_THAT(deser.columns, ElementsAre("x", "ts", "dur", "quantum_ts"));
  ASSERT_EQ(deser.cells.size(), 16u);
}

TEST(BinarySerializerTest, LargeStringAndBinary) {
  // TODO
}

TEST(BinarySerializerTest, RandomSizes) {
  auto tp = TraceProcessor::CreateInstance(trace_processor::Config());
  static constexpr size_t kMaxStringLen = 512;
  static constexpr uint32_t kNumCells = 3 * 1000;

  RunQueryChecked(tp.get(), "create table tab (a, b, c);");
  std::vector<SqlValue> expected;
  expected.reserve(kNumCells);
  std::deque<std::string> string_buf;  // Needs stable pointers
  std::minstd_rand0 rnd_engine(0);
  std::string insert_values;

  for (uint32_t i = 0; i < kNumCells; i++) {
    const uint32_t col = i % 3;
    if (col == 0)
      insert_values += "(";
    int type = rnd_engine() % 5;
    if (type == 0) {
      expected.emplace_back(SqlValue());  // NULL
      insert_values += "NULL";
    } else if (type == 1) {
      expected.emplace_back(SqlValue::Long(rnd_engine()));
      insert_values += std::to_string(expected.back().long_value);
    } else if (type == 2) {
      expected.emplace_back(SqlValue::Double(rnd_engine() * 1.0));
      insert_values += std::to_string(expected.back().double_value);
    } else if (type == 3 || type == 4) {
      size_t len = rnd_engine() % kMaxStringLen;
      std::string rndstr;
      rndstr.resize(len);
      for (size_t n = 0; n < len; n++)
        rndstr[n] = static_cast<char>(rnd_engine() % 256);
      auto rndstr_hex = base::ToHex(rndstr);
      if (type == 3) {
        insert_values += "\"" + rndstr_hex + "\"";
        string_buf.emplace_back(std::move(rndstr_hex));
        expected.emplace_back(SqlValue::String(string_buf.back().c_str()));
      } else {
        insert_values += "X'" + rndstr_hex + "'";
        string_buf.emplace_back(std::move(rndstr));
        expected.emplace_back(SqlValue::Bytes(string_buf.back().data(),
                                              string_buf.back().size()));
      }
    }

    if (col < 2) {
      insert_values += ",";
    } else {
      insert_values += "),";
      if (insert_values.size() > 1024 * 1024 || i == kNumCells - 1) {
        insert_values[insert_values.size() - 1] = ';';
        auto query = "insert into tab (a,b,c) values " + insert_values;
        insert_values = "";
        RunQueryChecked(tp.get(), query);
      }
    }
  }

  // Serialize and de-serialize with different batch and payload sizes.
  for (int rep = 0; rep < 100; rep++) {
    auto iter = tp->ExecuteQuery("select * from tab");
    BinarySerializer ser(std::move(iter));
    uint32_t cells_per_batch = 1 << (rnd_engine() % 8 + 2);
    uint32_t binary_payload_size = 1 << (rnd_engine() % 8 + 8);
    PERFETTO_DLOG("Iteration %d : cells=%u, bin_payload=%u",  rep, cells_per_batch, binary_payload_size);
    ser.set_batch_size_for_testing(cells_per_batch, binary_payload_size);
    TestDeserializer deser;
    deser.Deserialize(&ser);
    ASSERT_EQ(deser.cells.size(), expected.size());
    for (size_t i = 0; i < expected.size(); i++) {
      EXPECT_EQ(deser.cells[i], expected[i]) << "Cell " << i;
    }
  }
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
