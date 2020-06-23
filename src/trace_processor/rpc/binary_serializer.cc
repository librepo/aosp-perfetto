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

#include <vector>

#include "perfetto/ext/base/byte_vector.h"
#include "perfetto/protozero/packed_repeated_fields.h"
#include "perfetto/protozero/proto_utils.h"
#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"
#include "src/trace_processor/iterator_impl.h"

namespace perfetto {
namespace trace_processor {

namespace {

namespace pu = ::protozero::proto_utils;
using BatchProto = protos::pbzero::StreamingQueryResult::CellsBatch;
using ResultProto = protos::pbzero::StreamingQueryResult;
constexpr uint32_t kPaddingPrefix = 1 + pu::kMessageLengthFieldSize;

// template <size_t alignment>
// uint8_t* AlignUp(uint8_t* ptr) {
//   static_assert((alignment & (alignment - 1)) == 0, "alignment must be a pow2");
//   return reinterpret_cast<uint8_t*>(
//       (reinterpret_cast<uintptr_t>(ptr) + alignment - 1) & ~(alignment - 1));
// }

// TODO check this.
void WritePadding(uint8_t* start, uint32_t size) {

  // This matches the reserved field in trace_processor.proto.
  static constexpr uint32_t kPaddingFieldId = 7;
  static constexpr uint32_t kPaddingTag = pu::MakeTagLengthDelimited(kPaddingFieldId);

  uint8_t* wptr = start;
  *(wptr++) = static_cast<uint8_t>(kPaddingTag);

  PERFETTO_CHECK(size >= kPaddingPrefix);
  uint32_t pad_len = size - kPaddingPrefix;
  pu::WriteRedundantVarInt(pad_len, wptr);
  // The padding bytes will be left uninitialized, it's okay.
}

}  // namespace

BinarySerializer::BinarySerializer(Iterator iter)
    : iter_(iter.take_impl()), num_cols_(iter_->ColumnCount()) {}

BinarySerializer::~BinarySerializer() = default;

void BinarySerializer::Serialize(base::ByteVector* buf) {
  // TODO reserve.

  SerializeError(buf);

  // On the first call, write out the column names.
  if (!did_write_column_names_) {
    did_write_column_names_ = true;
    SerializeColumnNames(buf);
  }

  PERFETTO_DCHECK(!eof_reached_);

  // The buffer is filled in this way:
  // - Pre-allocate the |cells|, the one-byte-per-cell type: we know this size
  //   upfront and in most cases we are going to fill all cells_per_batch_.
  //   We will backfill the actual size of the array at the end, adding some
  //   proto-valid padding in case we didn't fill it all.
  // - Append all the strings as we iterate through the results. The rationale
  //   is that strings are typically the largest part of the result and we want
  //   to avoid copying these.
  // - While iterating, buffer varint, double and blob cells. They will be
  //   apppended at the end of the batch, after the strnig payload is known.

  const uint32_t initial_size = buf->size();

  // Reserve storage for the |cells| and for the |string_cells| header.
  static constexpr uint32_t kBatchTag =
      pu::MakeTagLengthDelimited(ResultProto::kBatchFieldNumber);
  static_assert(kBatchTag <= 127, "must fit in one byte");
  buf->push_back(static_cast<uint8_t>(kBatchTag));
  uint32_t batch_size_hdr = buf->size();
  buf->GrowBy(pu::kMessageLengthFieldSize);


  uint8_t* wptr = buf->GrowBy(cells_per_batch_ + 32);

  // NOTE: remember that |wptr| might change due to |buf|'s re-allocations
  // whenever |buf|'s resize() or GrowBy() are called.

  // First reserve the space for the |cells| section. This requires one byte
  // for the proto field tag, four bytes for the "size" header. The size will be
  // backfilled at the end, after having written all the cells.
  static constexpr uint32_t kCellsTag =
      pu::MakeTagLengthDelimited(BatchProto::kCellsFieldNumber);
  static_assert(kCellsTag <= 127, "must fit in one byte");
  *(wptr++) = static_cast<uint8_t>(kCellsTag);
  uint32_t cells_hdr_off = static_cast<uint32_t>(wptr - buf->data());
  wptr += pu::kMessageLengthFieldSize;
  const uint32_t cell_types_off = static_cast<uint32_t>(wptr - buf->data());
  // The +5 is to make sure we can always pad. Padding needs to be >1 bytes,
  // there doesn't seem to be a way to pad one byte with a valid proto.
  wptr += cells_per_batch_ + kPaddingPrefix;
  const uint32_t cell_types_end = static_cast<uint32_t>(wptr - buf->data());

  // Start the |string_cells|.
  static constexpr uint32_t kStringTag =
      pu::MakeTagLengthDelimited(BatchProto::kStringCellsFieldNumber);
  static_assert(kStringTag <= 127, "must fit in one byte");
  *(wptr++) = static_cast<uint8_t>(kStringTag);
  uint32_t strings_hdr_off = static_cast<uint32_t>(wptr - buf->data());
  wptr += pu::kMessageLengthFieldSize;
  uint32_t strings_start_off = static_cast<uint32_t>(wptr - buf->data());
  buf->ShrinkToPtr(wptr);

  // This keeps track of the overall size of the batch. It is used to decide if
  // we need to prematurely end the batch, even if the batch_split_threshold_ is
  // not reached. This is to guard against the degenerate case of appending a
  // lot of very large strings and ending up with an enormous batch.
  uint32_t approx_batch_size = buf->size() - initial_size + 32u;

  // Varints and doubles are written on stack-based storage and appended later.
  protozero::PackedVarInt varints;
  protozero::PackedFixedSizeInt<double> doubles;

  // We write blobs on a temporary heap buffer and append it at the end. Blobs
  // are extremely rare, trying to avoid copies is not worth the complexity.
  base::ByteVector blobs;

  uint32_t cell_idx = 0;
  bool batch_full = false;
  while (num_cols_ > 0) {  // Skip if the query didn't return any result.
    if (col_ >= num_cols_) {
      col_ = 0;
      if (!iter_->Next())
        break;  // EOF
    }

    // |col_| is incremented only at the end of the block. If one of the
    // AppendXXX() calls below fails because of lack of space, next time we
    // want to resume from the same column.

    auto value = iter_->Get(col_);
    uint8_t cell_type = BatchProto::CELL_INVALID;
    switch (value.type) {
      case SqlValue::Type::kNull: {
        cell_type = BatchProto::CELL_NULL;
        break;
      }
      case SqlValue::Type::kLong: {
        cell_type = BatchProto::CELL_VARINT;
        varints.Append(value.long_value);
        approx_batch_size += 4;  // Just a guess, doesn't need to be accurate.
        break;
      }
      case SqlValue::Type::kDouble: {
        cell_type = BatchProto::CELL_FLOAT64;
        approx_batch_size += sizeof(double);
        doubles.Append(value.double_value);
        break;
      }
      case SqlValue::Type::kString: {
        // Append the string to the one |string_cells| proto field, just use
        // \0 to separate each string. We are deliberately NOT emitting one
        // proto repeated field for each string: doing so significantly slows
        // slows down parsing on the JS side (go/postmessage-benchmark).
        cell_type = BatchProto::CELL_STRING;
        uint32_t len_with_nul = static_cast<uint32_t>(strlen(value.string_value) + 1);
        // PERFETTO_DLOG("Wstr %u %s", len_with_nul, value.string_value);  // DNS
        memcpy(buf->GrowBy(len_with_nul), value.string_value, len_with_nul);
        approx_batch_size += len_with_nul;
        break;
      }
      case SqlValue::Type::kBytes: {
        // Each blob is stored as its own repeated proto field, unlike strings.
        // Blobs are rare and don't incur in text-decoding overhead.
        cell_type = BatchProto::CELL_BLOB;
        uint32_t len = static_cast<uint32_t>(value.bytes_count);
        static constexpr uint32_t kBlobsTag =
            pu::MakeTagLengthDelimited(BatchProto::kBlobCellsFieldNumber);
        static_assert(kBlobsTag <= 127, "must fit in one byte");
        uint8_t* bptr = blobs.GrowBy(len + 16);  // Worst case.
        *(bptr++) = static_cast<uint8_t>(kBlobsTag);
        bptr = pu::WriteVarInt(len, bptr);
        memcpy(bptr, value.bytes_value, len);
        bptr += len;
        blobs.ShrinkToPtr(bptr);
        approx_batch_size += len + 4;  // 4 is a rough guess.
        break;
      }
    }

    (*buf)[cell_types_off + cell_idx] = cell_type;

    // TODO re-check the order of ++.

    // The wrapping + iter_->Next() is done in the beginning to deal with
    // the very first Next() call in one place.
    ++cell_idx;
    ++col_;

    if (cell_idx >= cells_per_batch_ ||
        approx_batch_size > batch_split_threshold_) {
      batch_full = true;
      break;
    }

  }  // for (cell)

  wptr = nullptr;  // Avoid accidentally depending on some previous value.

  // At this point |but| has been filled with all the strings.
  // Backfill the string size.
  uint32_t strings_size = buf->size() - strings_start_off;
  pu::WriteRedundantVarInt(strings_size, &(*buf)[strings_hdr_off]);

  // Backfill the cells size.
  pu::WriteRedundantVarInt(cell_idx, &(*buf)[cells_hdr_off]);

  PERFETTO_CHECK(cell_idx <= cells_per_batch_);
  uint32_t unused_cells = (cell_types_end - cell_types_off) -  cell_idx;
  WritePadding(&(*buf)[cell_types_end - unused_cells], unused_cells);

  // Append the |varint_cells|, which is a packed varint buffer.
  {
    static constexpr uint32_t kVarIntsTag =
        pu::MakeTagLengthDelimited(BatchProto::kVarintCellsFieldNumber);
    static_assert(kVarIntsTag <= 127, "must fit in one byte");
    const uint32_t varints_size = static_cast<uint32_t>(varints.size());
    wptr = buf->GrowBy(varints_size + 16);  // Worst case estimation.
    *(wptr++) = static_cast<uint8_t>(kVarIntsTag);
    wptr = pu::WriteVarInt(varints_size, wptr);
    memcpy(wptr, varints.data(), varints_size);
    buf->ShrinkToPtr(wptr + varints_size);
  }

  // Append the |float64_cells|, which is a packed fixed64 buffer.
  // TODO alignment. DNS
  {
    static constexpr uint32_t kDoublesTag =
        pu::MakeTagLengthDelimited(BatchProto::kFloat64CellsFieldNumber);
    static_assert(kDoublesTag <= 127, "must fit in one byte");
    const uint32_t doubles_size = static_cast<uint32_t>(doubles.size());
    wptr = buf->GrowBy(doubles_size + 16); // Worst case estimation.
    *(wptr++) = static_cast<uint8_t>(kDoublesTag);
    wptr = pu::WriteVarInt(doubles_size, wptr);
    memcpy(wptr, doubles.data(), doubles_size);
    buf->ShrinkToPtr(wptr + doubles_size);
  }

  // Append the blobs.
  memcpy(buf->GrowBy(blobs.size()), blobs.data(), blobs.size());

  if (!batch_full) {
    // If this is the last batch, write the EOF marker.
    eof_reached_ = true;
    static constexpr uint32_t kEofTag =
      pu::MakeTagVarInt(BatchProto::kIsLastBatchFieldNumber);
    static_assert(kEofTag <= 127, "must fit in one byte");
    buf->push_back(static_cast<uint8_t>(kEofTag));
    buf->push_back(1);
  }

  // Backfill the batch size.
  const uint32_t batch_size = buf->size() - batch_size_hdr - pu::kMessageLengthFieldSize;
  pu::WriteRedundantVarInt(batch_size, &(*buf)[batch_size_hdr]);

  SerializeError(buf);  // TODO DNS
}

void BinarySerializer::SerializeError(base::ByteVector* buf) {
if (iter_->Status().ok())
  return;

  // Write the error and return.
  static constexpr uint32_t kErrTag =
    pu::MakeTagLengthDelimited(ResultProto::kErrorFieldNumber);
  static_assert(kErrTag <= 127, "must fit in one byte");
  uint8_t* wptr = buf->GrowBy(16);
  *(wptr++) = static_cast<uint8_t>(kErrTag);
  std::string err = iter_->Status().message();
  // Make sure the |error| field is always non-zero if the query failed, so
  // the client can tell some error happened.
  if (err.empty())
    err = "Unknown error";
  wptr = pu::WriteVarInt(err.size(), wptr);
  buf->ShrinkToPtr(wptr);
  buf->Append(err.data(), err.size());
}

void BinarySerializer::SerializeColumnNames(base::ByteVector* buf) {
  for (uint32_t c = 0; c < num_cols_; c++) {
    std::string col_name = iter_->GetColumnName(c);
    uint8_t* wptr = buf->GrowBy(5 + col_name.size());

    static constexpr uint32_t kColNameTag =
        pu::MakeTagLengthDelimited(ResultProto::kColumnNamesFieldNumber);
    static_assert(kColNameTag <= 127, "must fit in one byte");
    *(wptr++) = static_cast<uint8_t>(kColNameTag);
    wptr = pu::WriteVarInt(col_name.size(), wptr);
    memcpy(wptr, col_name.data(), col_name.size());
    wptr += col_name.size();
    buf->ShrinkToPtr(wptr);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
