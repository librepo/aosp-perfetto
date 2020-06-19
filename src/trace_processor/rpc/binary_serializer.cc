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

template <size_t alignment>
uint8_t* AlignUp(uint8_t* ptr) {
  static_assert((alignment & (alignment - 1)) == 0, "alignment must be a pow2");
  return reinterpret_cast<uint8_t*>(
      (reinterpret_cast<uintptr_t>(ptr) + alignment - 1) & ~(alignment - 1));
}

}  // namespace

BinarySerializer::BinarySerializer(Iterator iter)
    : iter_(iter.take_impl()), num_cols_(iter_->ColumnCount()) {}

BinarySerializer::~BinarySerializer() = default;

void BinarySerializer::Serialize(base::ByteVector* buf) {
  // TODO errors.
  PERFETTO_CHECK(reinterpret_cast<uintptr_t>(buf->data()) % 4 == 0);

  // On the first call, write out the column names.
  if (!did_write_column_names_) {
    SerializeColumnNames(buf);
    did_write_column_names_ = true;
  }

  SerializeBatch(wptr, end);

  // If this is the last batch, write the EOF marker.
  if (eof_reached_) {
    const size_t old_size = buf->size();
    buf->resize(old_size + 2);
    wptr = &(*buf)[old_size];
    static constexpr uint32_t kEofTag =
      pu::MakeTagVarInt(BatchProto::kIsLastBatchFieldNumber);
    static_assert(kEofTag <= 127, "must fit in one byte");
    *(wptr++) = static_cast<uint8_t>(kEofTag);
    *(wptr++) = 1;
  }
}

void BinarySerializer::SerializeBatch(base::ByteVector* buf) {
  namespace pu = ::protozero::proto_utils;
  using BatchProto = protos::pbzero::StreamingQueryResult::CellsBatch;
  PERFETTO_DCHECK(!eof_reached_);

  // TODO write batch preamble or return size_t.

  // The buffer is filled in this way:
  // - Pre-allocate the |cells|, the one-byte-per-cell type: we know this size
  //   upfront and in most cases we are going to fill all cells_per_batch_.
  //   We will backfill the actual size of the array at the end, adding some
  //   proto-valid paddinig in case we didn't fill it all.
  // - Append all the strings as we iterate through the results. The rationale
  //   is that strings are typically the largest part of the result and we want
  //   to avoid copying these.
  // - While iterating, buffer varint, double and blob cells. They will be
  //   apppended at the end of the batch, after the strnig payload is known.

  // Reserve storage for the |cells| and for the |string_cells| header.
  // 32 is an over-estimation of the proto preamble for the header of the two
  // fields.
  const size_t initial_size = buf->size();
  buf->resize(initial_size + cells_per_batch_ + 32);
  uint8_t* wptr = &(*buf)[initial_size];

  // NOTE: remember that |wptr| might change due to |buf|'s re-allocations
  // whenever buf->resize() is called.

  // First reserve the space for the |cells| section. This requires one byte
  // for the proto field tag, four bytes for the length.
  static constexpr uint32_t kCellsTag =
      pu::MakeTagLengthDelimited(BatchProto::kCellsFieldNumber);
  static_assert(kCellsTag <= 127, "must fit in one byte");
  *(wptr++) = static_cast<uint8_t>(kCellsTag);
  uint32_t cells_size_off = static_cast<uint32_t>(wptr - buf.data());
  wptr += pu::kMessageLengthFieldSize;
  uint8_t* cell_types = wptr;
  wptr += cells_per_batch_;

  // Start the |string_cells|.
  static constexpr uint32_t kStringTag =
      pu::MakeTagLengthDelimited(BatchProto::kStringCellsFieldNumber);
  static_assert(kStringTag <= 127, "must fit in one byte");
  *(wptr++) = static_cast<uint8_t>(kStringTag);
  uint32_t strings_size_off = static_cast<uint32_t>(wptr - buf.data());
  wptr += pu::kMessageLengthFieldSize;
  uint32_t strings_start_off = static_cast<uint32_t>(wptr - buf.data());
  PERFETTO_DCHECK(wptr >= buf.begin() && wptr <= buf.end());
  buf->resize(static_cast<uint32_t>(wptr - buf.data()));

  // This keeps track of the overall size of the batch. Is used to decide if
  // we need to prematurely end the batch, even if the cells_per_batch_ is not
  // reached. This is to guard against the degenerate case of appending a lot
  // of very long strings and ending up with an enormous batch.
  uint32_t approx_batch_size = buf->size() - initial_size + 32;

  // Varints and doubles will be written onto the stack and appended later.
  protozero::PackedVarInt varints;
  protozero::PackedFixedSizeInt<double> doubles;

  // We write blobs on a temporary heap buffer and append it at the end. Blobs
  // are extremely rare, trying to avoid copies is not worth the complexity.
  base::ByteVector blobs;

  uint32_t cell_idx = 0;
  bool batch_full = false;
  for (;;) {
    PERFETTO_DCHECK(num_cols_ > 0);
    if (col_ >= num_cols_) {
      col_ = 0;
      if (!iter_->Next())
        break;  // EOF
    }

    if (cell_idx >= cells_per_batch_ ||
        approx_batch_size > batch_split_threshold_) {
      batch_full = true;
      break;
    }

    // |col_| is incremented only at the end of the block. If one of the
    // AppendXXX() calls below fails because of lack of space, next time we
    // want to resume from the same column.

    auto value = iter_->Get(col_);
    switch (value.type) {
      case SqlValue::Type::kNull: {
        cell_types[cell_idx] = BatchProto::CELL_NULL;
        break;
      }
      case SqlValue::Type::kLong: {
        cell_types[cell_idx] = BatchProto::CELL_VARINT;
        varints.Append(value.long_value);
        approx_batch_size += 4;  // Just a guess, doesn't need to be accurate.
        break;
      }
      case SqlValue::Type::kDouble: {
        cell_types[cell_idx] = BatchProto::CELL_DOUBLE;
        approx_batch_size += sizeof(double);
        doubles.Append(value.double_value);
        break;
      }
      case SqlValue::Type::kString: {
        cell_types[cell_idx] = BatchProto::CELL_STRING;
        size_t len_with_nul = strlen(value.string_value) + 1;
        const size_t old_size = buf->size();
        buf->resize(old_size + len_with_nul);
        wptr = &(*buf)[old_size];
        memcpy(wptr, value.string_value, len_with_nul);
        approx_batch_size += len_with_nul;
        break;
      }
      case SqlValue::Type::kBytes: {
        cell_types[cell_idx] = BatchProto::CELL_BLOB;
        uint32_t len = static_cast<uint32_t>(value.bytes_count);
        static constexpr uint32_t kBlobsTag =
            pu::MakeTagLengthDelimited(BatchProto::kBlobCellsFieldNumber);
        static_assert(kBlobsTag <= 127, "must fit in one byte");
        const uint32_t old_size = blobs.size();
        blobs.resize(old_size + 1 + 5 + len));  // Worst case.
        uint8_t* bptr = &blobs[old_size];
        *(bptr++) = static_cast<uint8_t>(kBlobsTag);
        bptr = pu::WriteVarInt(len, bptr);
        memcpy(bptr, value.bytes_value, len);
        bptr += len;
        PERFETTO_DCHECK(bptr >= blobs.begin() && bptr <= blobs.end());
        const uint32_t new_size = static_cast<uint32_t>(bptr - blobs.data());
        blobs.resize(new_size);
        approx_batch_size += new_size - old_size;
        break;
      }
    }

    // The wrapping + iter_->Next() is done in the beginning to deal with
    // the very first Next() call in one place.
    ++cell_idx;
    ++col_;
  }  // for (cell)

  // Backfill the cells size.
  uint32_t old_size = buf->size();
  pu::WriteRedundantVarInt(&(*buf)[cells_size_off], cell_idx);

  // Backfill the string size.
  uint32_t strings_size = old_size - strings_start_off;
  pu::WriteRedundantVarInt(&(*buf)[strings_size_off], strings_size);

  // Append the blobs, varint and double fields.
  buf->resize(old_size + blobs.size());
  memcpy(&(*buf)[old_size], blobs.data(), blobs.size());
  old_size = buf->size();


  // Append the |varint_cells|, which is a packed varint buffer.
  {
    static constexpr uint32_t kVarIntsTag =
        pu::MakeTagLengthDelimited(BatchProto::kVarintCellsFieldNumber);
    static_assert(kVarIntsTag <= 127, "must fit in one byte");
    const uint32_t varints_size = static_cast<uint32_t>(varints.size());
    buf->resize(old_size + 10 + varints_size);  // Worst case estimation.
    wptr = &(*buf)[old_size];
    *(wptr++) = static_cast<uint8_t>(kVarIntsTag);
    wptr = pu::WriteRedundantVarInt(wptr, varints_size);
    memcpy(wptr, doubles.data(), varints_size);
    PERFETTO_DCHECK(wptr >= buf->begin() && wptr <= buf->end());
    const uint32_t new_size = static_cast<uint32_t>(wptr - buf->data());
    buf->resize(new_size);
    wptr = &(*buf)[new_size];
    old_size = new_size;
  }


  // Append the |float64_cells|, which is a packed fixed64 buffer.
  // TODO alignment. DNS
  {
    static constexpr uint32_t kDoublesTag =
        pu::MakeTagLengthDelimited(BatchProto::kFloat64CellsFieldNumber);
    static_assert(kDoublesTag <= 127, "must fit in one byte");
    const uint32_t doubles_size = static_cast<uint32_t>(doubles.size());
    buf->resize(old_size + 10 + doubles_size);  // Worst case estimation.
    wptr = &(*buf)[old_size];
    *(wptr++) = static_cast<uint8_t>(kDoublesTag);
    wptr = pu::WriteRedundantVarInt(wptr, doubles_size);
    memcpy(wptr, doubles.data(), doubles_size);
    PERFETTO_DCHECK(wptr >= buf->begin() && wptr <= buf->end());
    const uint32_t new_size = static_cast<uint32_t>(wptr - buf->data());
    buf->resize(new_size);
    wptr = &(*buf)[new_size];
    old_size = new_size;
  }

  if (!batch_full)
    eof_reached_ = true;
}


}  // namespace trace_processor
}  // namespace perfetto
