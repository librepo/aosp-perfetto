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

#include "src/trace_processor/iterator_impl.h"

#include <vector>

namespace perfetto {
namespace trace_processor {

namespace {

uint32_t PtrDiff(uint8_t* begin, uint8_t* end) {
  PERFETTO_DCHECK(end >= begin && end - begin < (1 << 30));
  return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(end) -
                               reinterpret_cast<uintptr_t>(begin));
}

template <size_t alignment>
uint8_t* AlignUp(uint8_t* ptr) {
  static_assert((alignment & (alignment - 1)) == 0, "alignment must be a pow2");
  return reinterpret_cast<uint8_t*>(
      (reinterpret_cast<uintptr_t>(ptr) + alignment - 1) & ~(alignment - 1));
}

template <typename T>
uint8_t* AppendAligned(T value, uint8_t* ptr) {
  ptr = AlignUp<sizeof(T)>(ptr);
  memcpy(reinterpret_cast<T*>(ptr), &value, sizeof(value));
  ptr += sizeof(value);
  return ptr;
}

uint32_t TypeAndSize(uint8_t type, size_t size) {
  PERFETTO_DCHECK(size < (1u << 23));
  return (static_cast<uint32_t>(type) << 24) | static_cast<uint32_t>(size);
}

// Each buffer passed to Serialize() is filled with one or more sections.
// Each section consist of a 32-bit header ([8 bit type][24 bit len]) followed
// by the section data.
// A section always starts at a 32-bit-aligned boundary. The 24 bit length is
// not rounded up (i.e. the reader needs to realign the pointer before skipping
// to the next section).
// Example:
// +------+--------------------+-------------------------------+
// | Addr | Header (32 bit)    | section payload               |
// +------+--------------------+-------------------------------+
// | 0    | type:C, len: 17    | col_name_1 \0 col_name2 \0    |
// +------+--------------------+-------------------------------+
// | 24   | type:D, len: 2048  | Cells data (see below)        |
// +------+--------------------+-------------------------------+
// | 2076 | type:0, len: 0     | EOF (end of sections)         |
// +------+--------------------+-------------------------------+
//
// Where 24   : AlignUp(4 /* size of header of section 0 */ + 17)
//       2076 : AlignUp(24 /* start of section 1 */         + 4 /*hdr*/ + 2048)
//
// Note that not all sections will be present at all times. Only the EOF
// section is guaranteed to be always present. When making a large query the
// expected outupt is:
// Serialize(1st call):  [ column names section ] [ data section ]
// Serialize(2nd call):  [ data section ]
// Serialize(last call): [ data section ] [eof]

// Cells data section
// ------------------
// The cells data is organized in sub-sections using the same encoding.
// All subsections store per-cell data contigously, scanning by row -> col.
// E.g., if there 5 columns, cell 2 = (row 0, col 2), cell 5 = (row 1, col 0)
// and so on.
// Subsection 't': cell types, one byte per cell identifying the type.
// Subsection 'b': binary payload: payload for int*, double and bytes cells.
// Subsection 's': string payload: payload for string cells.
//
// If the cell is of type {int*, double, bytes} the payload will be stored
// in the subsection 'b' (binary payload). If the cell is of type string, the
// payload will be stored in the subsection 's'. This is to allow fast string
// decoding in JavaScript (see https://goto.google.com/postmessage-benchmark).
//
// Example:
// +---------------+-----------------------------------------------------------+
// | 't', len=100  | [int8, int8, int32, string, int32, bytes, string, 0, ...] |
// +---------------+-----------------------------------------------------------+
// | 'b', len=1024 | [42, 43, 100000, 200000, x03\xF0\xF1\xF2                  |
// +---------------+-----------------------------------------------------------+
// | 's', len=32   | string1 \0 string 2 \0                                    |
// +---------------+-----------------------------------------------------------+
// Resulting cells:
// 0. Type: int8,    value = 42
// 1. Type: int8,    value = 43
// 2. Type: int32,   value = 100000
// 3. Type: string,  value = 'string1'
// 4. Type: int32,   value = 200000
// 5. Type: bytes,   value = {F0, F1, F2}
// 6. Type: string,  value = 'string2'
// 7. Type: 0        End of cells

// In order to avoid copies both the 't' and the 'b' sections are over-sized.
// Their payload will often be < their size (as per the sub-section header).
// The decoder is expected to iterate on the 't' section and stop at the first
// cell of type 0 (end-of-cells terminator).

constexpr uint8_t kSectionColNames = 'C';
constexpr uint8_t kSectionCellBatch = 'D';
constexpr uint8_t kSectionEOF = 'Z';  // This is the last batch.

constexpr uint8_t kSubSectionCellTypes = 't';
constexpr uint8_t kSubSectionBinPayload = 'b';
constexpr uint8_t kSubSectionStrPayload = 's';
constexpr uint32_t kCellsPerBatch = 1024;
constexpr uint32_t kBinaryPayloadSize = 2048;

constexpr uint8_t kCellTypeEof = 0x00;
constexpr uint8_t kCellTypeInt8 = 0x01;
constexpr uint8_t kCellTypeInt16 = 0x02;
constexpr uint8_t kCellTypeInt32 = 0x03;
constexpr uint8_t kCellTypeInt64 = 0x04;
constexpr uint8_t kCellTypeDouble = 0x05;
constexpr uint8_t kCellTypeString = 0x06;
constexpr uint8_t kCellTypeBytes = 0x07;
constexpr uint8_t kCellTypeNull = 0x0f;

}  // namespace

BinarySerializer::BinarySerializer(IteratorImpl iter)
    : iter_(std::move(iter)), num_cols_(iter_.ColumnCount()) {}

size_t BinarySerializer::Serialize(void* out_buf, size_t buf_size) {
  // TODO Propagate errors.

  if (eof_reached_) {
    PERFETTO_DCHECK(false);  // If this comes from our own codebase, its a bug.
    return 0;
  }

  uint8_t* start = static_cast<uint8_t*>(out_buf);
  uint8_t* wptr = start;
  uint8_t* end = wptr + buf_size;
  PERFETTO_CHECK(reinterpret_cast<uintptr_t>(wptr) % 4 == 0);
  PERFETTO_CHECK(buf_size >= 16);  // SerializeXXX() calls make extra checks.

  // On the first call, write out the column names.
  if (!did_write_column_names_) {
    // |did_write_column_names_| is set to true only at the end so that if a
    // SerializeXXX() call fails because there isn't enough space, the headers
    // are re-emitted on the next call.
    auto section_size = SerializeColumnNames(wptr, end);
    if (section_size == 0)
      return 0;
    wptr = AlignUp<4>(wptr + section_size);
  }

  // On each call, write out a batch with the cells data left. This will set
  // |eof_reached_| to true if the last batch is reached.
  size_t section_size = SerializeBatch(wptr, end);
  if (section_size == 0)
    return 0;  // Not enough space to serialize the batch.
  wptr = AlignUp<4>(wptr + section_size);

  // If this is the last batch, write the EOF marker.
  if (eof_reached_) {
    if (PtrDiff(start, wptr) <= buf_size - 8)
      return 0;
    wptr = AppendAligned(TypeAndSize(kSectionEOF, 0), wptr);
  }

  PERFETTO_CHECK(wptr <= end);
  PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(wptr) % 4 == 0);
  did_write_column_names_ = true;
  return static_cast<size_t>(wptr - start);
}

size_t BinarySerializer::SerializeColumnNames(uint8_t* begin, uint8_t* end) {
  PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(begin) % 4 == 0);
  PERFETTO_DCHECK(!did_write_column_names_);

  // Will backfill the uint32 section header at the end, when the size is known.
  uint8_t* wptr = begin + 4;

  for (uint32_t c = 0; c < num_cols_; c++) {
    std::string col_name = iter_.GetColumnName(c);
    const size_t name_len_with_nul = col_name.size() + 1;
    if (wptr + name_len_with_nul >= end)
      return 0;  // Not enough space left.

    // Writes the column name including the \0 terminator. \0 is used to split
    // column names in the decoder.
    memcpy(wptr, col_name.c_str(), name_len_with_nul);
    wptr += name_len_with_nul;
  }

  uint32_t section_size = PtrDiff(begin, wptr);
  AppendAligned(TypeAndSize(kSectionColNames, section_size - 4), begin);
  return section_size;
}

size_t BinarySerializer::SerializeBatch(uint8_t* begin, uint8_t* end) {
  PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(begin) % 4 == 0);
  PERFETTO_DCHECK(!eof_reached_);

  // The first 4 bytes (the section header) will be back-filled at the very end,
  // when the length of the total of all sub-sections is known.
  uint8_t* wptr = begin + 4;

  size_t min_buf_needed =
      4 + kCellsPerBatch        // For the cell types section + header
      + 4 + kBinaryPayloadSize  // For the binary payload section + header
      + 4                       // For the string payload section header
      + 32;  // Conservative assumption for rounding up and aligning the above.

  if (wptr + min_buf_needed >= end)
    return 0;

  // Reserve the "cell types" subsection (its size is known upfront).
  static_assert(kCellsPerBatch % 4 == 0, "must be 32-bit aligned");
  wptr = AppendAligned(TypeAndSize(kSubSectionCellTypes, kCellsPerBatch), wptr);
  uint8_t* cell_types = wptr;
  memset(reinterpret_cast<uint32_t*>(cell_types), kCellTypeEof, kCellsPerBatch);
  wptr += kCellsPerBatch;

  // Reserve the "binary payload" subsection (its size is known upfront).
  static_assert(kBinaryPayloadSize % 4 == 0, "must be 32-bit aligned");

  wptr = AppendAligned(TypeAndSize(kSubSectionBinPayload, kBinaryPayloadSize),
                       wptr);
  uint8_t* bin_payload = wptr;
  wptr += kBinaryPayloadSize;
  uint8_t* const bin_payload_end = wptr;

  // This will be written at the end because, unlike the cel types and binary
  // payload, we don't know the size upfront.
  uint8_t* str_payload_hdr = wptr;
  wptr += sizeof(uint32_t);
  uint8_t* str_payload = wptr;

  // TODO check boundary.

  uint32_t cell_idx = 0;
  bool batch_full = false;
  for (;;) {
    // HERE iterator might not need a next() call.
    PERFETTO_DCHECK(num_cols_ > 0);
    if (col_ >= num_cols_) {
      col_ = 0;
      if (!iter_.Next())
        break;  // EOF
    }

    // |col_| is incremented only at the end of the block. If one of the
    // AppendXXX() calls below fails because of lack of space, next time we
    // want to resume from the same column.

    auto value = iter_.Get(col_);
    switch (value.type) {
      case SqlValue::Type::kNull: {
        cell_types[cell_idx] = kCellTypeNull;
        break;
      }
      case SqlValue::Type::kLong: {
        // Worst case: 8 bytes to realign the pointer + 8 bytes for the write.
        // This is conservative, not worth bothering with case-by-case math.
        if (bin_payload + 16 >= bin_payload_end) {
          // The next Serialize() will continue from this column (included).
          batch_full = true;
          break;
        }
        const int64_t lv = value.long_value;
        if (lv >= CHAR_MIN && lv <= CHAR_MAX) {
          cell_types[cell_idx] = kCellTypeInt8;
          bin_payload = AppendAligned(static_cast<int8_t>(lv), bin_payload);
        } else if (lv >= SHRT_MIN && lv <= SHRT_MAX) {
          cell_types[cell_idx] = kCellTypeInt16;
          bin_payload = AppendAligned(static_cast<int16_t>(lv), bin_payload);
        } else if (lv >= INT_MIN && lv <= INT_MAX) {
          cell_types[cell_idx] = kCellTypeInt32;
          bin_payload = AppendAligned(static_cast<int32_t>(lv), bin_payload);
        } else {
          cell_types[cell_idx] = kCellTypeInt64;
          bin_payload = AppendAligned(static_cast<int64_t>(lv), bin_payload);
        }
        break;
      }
      case SqlValue::Type::kDouble: {
        if (bin_payload + 16 >= bin_payload_end) {
          batch_full = true;
          break;
        }
        cell_types[cell_idx] = kCellTypeDouble;
        bin_payload = AppendAligned(value.double_value, bin_payload);
        break;
      }
      case SqlValue::Type::kBytes: {
        // Unlike string, bytes go into the binary payload area, together with
        // ints / doubles.
        cell_types[cell_idx] = kCellTypeBytes;
        uint32_t len = static_cast<uint32_t>(value.bytes_count);
        if (bin_payload + 4 + len >= bin_payload_end) {
          batch_full = true;
          break;
        }
        // Append a (unaligned) 32-bit word with the length and then the blob.
        memcpy(bin_payload, &len, sizeof(len));
        bin_payload += sizeof(len);
        memcpy(bin_payload, value.bytes_value, len);
        bin_payload += len;
        break;
      }
      case SqlValue::Type::kString: {
        cell_types[cell_idx] = kCellTypeString;
        size_t len_with_nul = strlen(value.string_value) + 1;  // Include \0.
        if (str_payload + len_with_nul >= end) {
          batch_full = true;
          break;
        }
        memcpy(str_payload, value.string_value, len_with_nul);
        str_payload += len_with_nul;
        break;
      }
    }

    if (++cell_idx >= kCellsPerBatch)
      batch_full = true;

    if (batch_full)
      break;

    // The wrapping + iter_.Next() is done in the beginning to deal with
    // the very first Next() call in one place.
    ++col_;
  }  // for (cell)

  // TODO propagate batch_full.

  // The size of the string payload, the last subsection is known only at the
  // end of the batch (the other subsections have a fixed size).
  size_t str_payload_size = PtrDiff(str_payload_hdr, str_payload) - 4;
  wptr = AppendAligned(TypeAndSize(kSubSectionStrPayload, str_payload_size),
                       str_payload_hdr);

  // And finally we can compute the size of the overall batch.
  AppendAligned(TypeAndSize(kSubSectionStrPayload, str_payload_size),
                str_payload_hdr);

  auto section_size = static_cast<uint32_t>(PtrDiff(begin, wptr));
  AppendAligned(TypeAndSize(kSectionCellBatch, section_size - 4), begin);

  if (!batch_full)
    eof_reached_ = true;

  return section_size;
}

}  // namespace trace_processor
}  // namespace perfetto
