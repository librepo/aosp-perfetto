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

#include "src/trace_processor/rpc/query_result_serializer.h"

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

// The reserved field in trace_processor.proto.
static constexpr uint32_t kPaddingFieldId = 7;

uint8_t MakeLenDelimTag(uint32_t field_num) {
  uint32_t tag = pu::MakeTagLengthDelimited(field_num);
  PERFETTO_DCHECK(tag <= 127);  // Must fit in one byte.
  return static_cast<uint8_t>(tag);
}

// Writes a padding varint. It writes a sequence of 0x80 0x80 ... 0x00, which
// decodes as a redundant zero.
void WritePaddingShort(uint8_t* start, uint32_t size) {
  PERFETTO_CHECK(size > 1 && size < 10);
  uint8_t* wptr = start;
  *(wptr++) = pu::MakeTagVarInt(kPaddingFieldId);
  for (uint32_t i = 0; i < size - 2; i++)
    *(wptr++) = 0x80;
  *(wptr++) = 0;
}

// Write a longer padding using a length-delimited field.
void WritePadding(uint8_t* start, uint32_t size) {
  uint8_t* wptr = start;
  *(wptr++) = MakeLenDelimTag(kPaddingFieldId);

  PERFETTO_CHECK(size >= kPaddingPrefix);
  uint32_t pad_len = size - kPaddingPrefix;
  pu::WriteRedundantVarInt(pad_len, wptr);
  // The padding bytes are deliberately left uninitialized.
}

}  // namespace

QueryResultSerializer::QueryResultSerializer(Iterator iter)
    : iter_(iter.take_impl()), num_cols_(iter_->ColumnCount()) {}

QueryResultSerializer::~QueryResultSerializer() = default;

bool QueryResultSerializer::Serialize(base::ByteVector* buf) {
  PERFETTO_CHECK(!eof_reached_);

  // In non-production builds avoid the big reservation. This is to avoid hiding
  // bugs that aciddentaly depend on pointer stability across resizes.
#if !PERFETTO_DCHECK_IS_ON()
  buf->reserve(buf->size() + batch_split_threshold_ + 4096);
#endif

  if (!did_write_column_names_) {
    SerializeColumnNames(buf);
    did_write_column_names_ = true;
  }

  // In case of an error we still want to go through SerializeBatch(). That will
  // write an empty batch with the EOF marker. Errors can happen also in the
  // middle of a query, not just before starting it.

  SerializeBatch(buf);
  MaybeSerializeError(buf);

  return !eof_reached_;
}

void QueryResultSerializer::SerializeBatch(base::ByteVector* buf) {
  // The buffer is filled in this way:
  // - Pre-allocate the |cells|, the one-byte-per-cell type: we know this size
  //   upfront and in most cases we are going to fill all cells_per_batch_.
  //   Writing them into another buffer and then copying them would be silly.
  //   We will backfill the actual size of the array at the end, adding some
  //   proto-valid padding in case we didn't fill it all.
  // - Append all the strings as we iterate through the results. The rationale
  //   is that strings are typically the largest part of the result and we want
  //   to avoid copying these.
  // - While iterating, buffer varint, double and blob cells. They will be
  //   apppended at the end of the batch, after the strnig payload is known.

  const uint32_t initial_size = static_cast<uint32_t>(buf->size());

  // Reserve storage for the |cells| and for the |string_cells| header.
  buf->push_back(MakeLenDelimTag(ResultProto::kBatchFieldNumber));
  uint32_t batch_size_hdr = static_cast<uint32_t>(buf->size());
  buf->GrowBy(pu::kMessageLengthFieldSize);

  uint8_t* wptr = buf->GrowBy(cells_per_batch_ + 32);

  // NOTE: remember that |wptr| might change due to |buf|'s re-allocations
  // whenever |buf|'s resize() or GrowBy() are called.

  // First reserve the space for the |cells| section. This requires one byte
  // for the proto field tag, four bytes for the "size" header. The size will be
  // backfilled at the end, after having written all the cells.
  *(wptr++) = MakeLenDelimTag(BatchProto::kCellsFieldNumber);
  uint32_t cells_hdr_off = static_cast<uint32_t>(wptr - buf->data());
  wptr += pu::kMessageLengthFieldSize;
  const uint32_t cell_types_off = static_cast<uint32_t>(wptr - buf->data());
  // The +5 is to make sure we can always pad. Padding needs to be >1 bytes,
  // there doesn't seem to be a way to pad one byte with a valid proto.
  wptr += cells_per_batch_ + kPaddingPrefix;
  const uint32_t cell_types_end = static_cast<uint32_t>(wptr - buf->data());

  // Start the |string_cells|.
  *(wptr++) = MakeLenDelimTag(BatchProto::kStringCellsFieldNumber);
  uint32_t strings_hdr_off = static_cast<uint32_t>(wptr - buf->data());
  wptr += pu::kMessageLengthFieldSize;
  uint32_t strings_start_off = static_cast<uint32_t>(wptr - buf->data());
  buf->ShrinkToPtr(wptr);

  // This keeps track of the overall size of the batch. It is used to decide if
  // we need to prematurely end the batch, even if the batch_split_threshold_ is
  // not reached. This is to guard against the degenerate case of appending a
  // lot of very large strings and ending up with an enormous batch.
  auto approx_batch_size = static_cast<uint32_t>(buf->size() - initial_size);

  // Varints and doubles are written on stack-based storage and appended later.
  protozero::PackedVarInt varints;
  protozero::PackedFixedSizeInt<double> doubles;

  // We write blobs on a temporary heap buffer and append it at the end. Blobs
  // are extremely rare, trying to avoid copies is not worth the complexity.
  base::ByteVector blobs;

  uint32_t cell_idx = 0;
  bool batch_full = false;

  // Skip block if the query didn't return any result (e.g. CREATE TABLE).
  while (num_cols_ > 0) {
    // Next needs to be called before iterating on a row. col_ is initialized
    // at MAX_INT in the constructor, so in the very first iteration this causes
    // a Next() call.
    if (col_ >= num_cols_) {
      col_ = 0;
      if (!iter_->Next())
        break;  // EOF or error.
    }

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
        uint32_t len_with_nul =
            static_cast<uint32_t>(strlen(value.string_value) + 1);
        memcpy(buf->GrowBy(len_with_nul), value.string_value, len_with_nul);
        approx_batch_size += len_with_nul;
        break;
      }
      case SqlValue::Type::kBytes: {
        // Each blob is stored as its own repeated proto field, unlike strings.
        // Blobs are rare and don't incur in text-decoding overhead.
        cell_type = BatchProto::CELL_BLOB;
        uint32_t len = static_cast<uint32_t>(value.bytes_count);
        uint8_t* bptr = blobs.GrowBy(len + 16);  // Worst case.
        *(bptr++) = MakeLenDelimTag(BatchProto::kBlobCellsFieldNumber);
        bptr = pu::WriteVarInt(len, bptr);
        memcpy(bptr, value.bytes_value, len);
        bptr += len;
        blobs.ShrinkToPtr(bptr);
        approx_batch_size += len + 4;  // 4 is a rough guess.
        break;
      }
    }

    (*buf)[cell_types_off + cell_idx] = cell_type;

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

  // Remember that we reserved space for |cells_per_batch_| at the beginning,
  // without knowing upfront how many cells we were going to fill. Now that we
  // know that, backfill their size. Then append padding to cover the space
  // between the last valid cell and the start of |strings|.
  PERFETTO_CHECK(cell_idx <= cells_per_batch_);
  pu::WriteRedundantVarInt(cell_idx, &(*buf)[cells_hdr_off]);
  uint32_t unused_cells = (cell_types_end - cell_types_off) - cell_idx;
  WritePadding(&(*buf)[cell_types_end - unused_cells], unused_cells);

  // Backfill the string size.
  auto strings_size = static_cast<uint32_t>(buf->size() - strings_start_off);
  pu::WriteRedundantVarInt(strings_size, &(*buf)[strings_hdr_off]);

  // Append the |varint_cells|, copying over the packed varint buffer.
  const uint32_t varints_size = static_cast<uint32_t>(varints.size());
  if (varints_size > 0) {
    wptr = buf->GrowBy(varints_size + 16);  // Worst case estimation.
    *(wptr++) = MakeLenDelimTag(BatchProto::kVarintCellsFieldNumber);
    wptr = pu::WriteVarInt(varints_size, wptr);
    memcpy(wptr, varints.data(), varints_size);
    buf->ShrinkToPtr(wptr + varints_size);
  }

  // Append the |float64_cells|, copying over the packed fixed64 buffer. This is
  // appended at a 64-bit aligned offset, so that JS can access these by overlay
  // a TypedArray, without extra copies.
  const uint32_t doubles_size = static_cast<uint32_t>(doubles.size());
  if (doubles_size > 0) {
    uint8_t preamble[16];
    uint8_t* pptr = &preamble[0];
    *(pptr++) = MakeLenDelimTag(BatchProto::kFloat64CellsFieldNumber);
    pptr = pu::WriteVarInt(doubles_size, pptr);
    uint32_t preamble_size = static_cast<uint32_t>(pptr - &preamble[0]);
    PERFETTO_DCHECK(preamble_size <= sizeof(preamble));

    // The byte after the preamble must start at a 64bit-aligned offset.
    // The padding needs to be > 1 Byte because of proto encoding.
    const uint32_t off = static_cast<uint32_t>(buf->size() + preamble_size);
    const uint32_t aligned_off = (off + 7) & ~7u;
    uint32_t padding = aligned_off - off;
    if (padding == 1)
      padding = 9;

    // 32 below is an over-estimattion for padding and proto preamble.
    wptr = buf->GrowBy(doubles_size + 32);
    if (padding > 0) {
      WritePaddingShort(wptr, padding);
      wptr += padding;
    }
    memcpy(wptr, preamble, preamble_size);
    wptr += preamble_size;
    PERFETTO_DCHECK(reinterpret_cast<uintptr_t>(wptr) % 8 == 0);
    memcpy(wptr, doubles.data(), doubles_size);
    buf->ShrinkToPtr(wptr + doubles_size);
  }  // if (doubles_size > 0)

  // Append the blobs.
  memcpy(buf->GrowBy(blobs.size()), blobs.data(), blobs.size());

  // If this is the last batch, write the EOF field.
  if (!batch_full) {
    eof_reached_ = true;
    static constexpr uint32_t kEofTag =
        pu::MakeTagVarInt(BatchProto::kIsLastBatchFieldNumber);
    static_assert(kEofTag <= 127, "must fit in one byte");
    buf->push_back(static_cast<uint8_t>(kEofTag));
    buf->push_back(1);
  }

  // Finally backfill the size of the whole |batch| sub-message.
  const uint32_t batch_size = static_cast<uint32_t>(
      buf->size() - batch_size_hdr - pu::kMessageLengthFieldSize);
  pu::WriteRedundantVarInt(batch_size, &(*buf)[batch_size_hdr]);
}

void QueryResultSerializer::MaybeSerializeError(base::ByteVector* buf) {
  if (iter_->Status().ok())
    return;

  // Write the error and return.
  uint8_t* wptr = buf->GrowBy(16);
  *(wptr++) = MakeLenDelimTag(ResultProto::kErrorFieldNumber);
  std::string err = iter_->Status().message();
  // Make sure the |error| field is always non-zero if the query failed, so
  // the client can tell some error happened.
  if (err.empty())
    err = "Unknown error";
  wptr = pu::WriteVarInt(err.size(), wptr);
  buf->ShrinkToPtr(wptr);
  buf->Append(err.data(), err.size());
}

void QueryResultSerializer::SerializeColumnNames(base::ByteVector* buf) {
  PERFETTO_DCHECK(!did_write_column_names_);
  for (uint32_t c = 0; c < num_cols_; c++) {
    std::string col_name = iter_->GetColumnName(c);
    uint8_t* wptr = buf->GrowBy(5 + col_name.size());

    *(wptr++) = MakeLenDelimTag(ResultProto::kColumnNamesFieldNumber);
    wptr = pu::WriteVarInt(col_name.size(), wptr);
    memcpy(wptr, col_name.data(), col_name.size());
    wptr += col_name.size();
    buf->ShrinkToPtr(wptr);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
