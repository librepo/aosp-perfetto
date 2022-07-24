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

#include "src/trace_processor/util/zip_reader.h"

#include <time.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/util/gzip_utils.h"

namespace perfetto {
namespace trace_processor {
namespace util {

namespace {
template <typename T>
T BRead(const uint8_t** ptr) {
  T res{};
  memcpy(base::AssumeLittleEndian(&res), *ptr, sizeof(T));
  *ptr += sizeof(T);
  return res;
}

}  // namespace

ZipReader::ZipReader() = default;
ZipReader::~ZipReader() = default;

void ZipReader::Push(const void* data, size_t len) {
  if (buf_used_ + len > buf_.size()) {
    // Grow the buffer.
    auto new_buf = base::PagedMemory::Allocate(
        std::max(buf_.size() * 2, base::AlignUp<4096>(buf_used_ + len)));
    if (buf_.IsValid()) {
      memcpy(new_buf.Get(), buf_.Get(), buf_used_);
    }
    buf_ = std::move(new_buf);
  }

  uint8_t* dst = static_cast<uint8_t*>(buf_.Get()) + buf_used_;
  memcpy(dst, data, len);
  buf_used_ += len;

  while (ParseIncrementally()) {
  }
}

bool ZipReader::ParseIncrementally() {
  // TODO handle Central directory file header

  const uint8_t* src = static_cast<const uint8_t*>(buf_.Get()) + bytes_parsed_;
  PERFETTO_DCHECK(bytes_parsed_ <= buf_used_);
  size_t avail = buf_used_ - bytes_parsed_;

  const size_t kMinHdrSize = 30;
  if (avail < kMinHdrSize)
    return false;  // Not enough to read a local file header.

  auto signature = BRead<uint32_t>(&src);
  auto version = BRead<uint16_t>(&src);
  auto flags = BRead<uint16_t>(&src);
  auto compression = BRead<uint16_t>(&src);
  auto mtime = BRead<uint16_t>(&src);
  auto mdate = BRead<uint16_t>(&src);
  auto crc32 = BRead<uint32_t>(&src);
  auto compressed_size = BRead<uint32_t>(&src);
  auto uncompressed_size = BRead<uint32_t>(&src);
  auto fname_len = BRead<uint16_t>(&src);
  auto extra_field_len = BRead<uint16_t>(&src);
  // src now points to the end of the header, the beginning of fname.

  size_t payload_start = fname_len + extra_field_len;
  size_t payload_size = payload_start + compressed_size;

  if (avail < kMinHdrSize + payload_size)
    return false;  // Not enough to get to the end of uncompressed data.

  files_.emplace_back(this);
  ZipFile& zf = files_.back();

  zf.name_.append(reinterpret_cast<const char*>(src), fname_len);
  src += fname_len;
  src += extra_field_len;  // TODO extra field? DNS.

  struct tm mdt {};

  // DOS format: 7 bits year, 4 bits month, 5 bits day.
  mdt.tm_year = 1980 + (mdate >> (16 - 7)) - 1900;
  mdt.tm_mon = (mdate >> (16 - 7 - 4)) & 0x0f;
  mdt.tm_mday = mdate & 0x1f;

  // DOS format: 5 bits hour, 6 bits minute, 5 bits second.
  mdt.tm_hour = mdate >> (16 - 5);
  mdt.tm_min = (mdate >> (16 - 5 - 6)) & 0x3f;
  mdt.tm_sec = mdate & 0x1f;

  zf.mtime_ = static_cast<uint64_t>(mktime(&mdt));
  zf.uncompressed_size_ = uncompressed_size;
  zf.compressed_size_ = compressed_size;
  zf.off_ = static_cast<size_t>(src - static_cast<const uint8_t*>(buf_.Get()));

  if (compression == 0) {
    zf.compression_ = ZipFile::Compression::kNoCompression;
  } else if (compression == 8) {
    zf.compression_ = ZipFile::Compression::kDeflate;
  } else {
    zf.compression_ = ZipFile::Compression::kUnsupported;
  }

  PERFETTO_LOG("sig:%x  v=%x fl=%x com=%x  crc=%x s=%u/%u %s name=%s, ptr=%p",
               signature, version, flags, compression, crc32, compressed_size,
               uncompressed_size, asctime(&mdt), zf.name_.c_str(),
               reinterpret_cast<const void*>(src));
  base::ignore_result(mtime + mdate);
  bytes_parsed_ += kMinHdrSize + payload_size;
  return true;
}

ZipFile::~ZipFile() = default;
ZipFile::ZipFile(ZipFile&) noexcept = default;
ZipFile::ZipFile(const ZipFile&) = default;

std::vector<uint8_t> ZipFile::Decompress() const {
  PERFETTO_DCHECK(data());  // DNS

  if (compression_ == Compression::kNoCompression)
    return std::vector<uint8_t>(data(), data() + compressed_size_);

  if (compression_ == Compression::kUnsupported)
    return std::vector<uint8_t>();

  if (!IsGzipSupported()) {
    PERFETTO_ELOG(
        "Cannot open zip file. Gzip is not enabled in the current build");
    return std::vector<uint8_t>();
  }

  GzipDecompressor dec(GzipDecompressor::InputMode::kRawDeflate);
  dec.Feed(data(), compressed_size_);

  std::vector<uint8_t> dec_buf;
  dec_buf.resize(uncompressed_size_);
  auto res = dec.ExtractOutput(dec_buf.data(), dec_buf.size());
  using ResultCode = GzipDecompressor::ResultCode;
  if (!(res.ret == ResultCode::kEof ||
        (res.ret == ResultCode::kOk && uncompressed_size_ == 0))) {
    PERFETTO_ELOG(
        "Zip decompression error (%d) on %s (compressed: %zu, uncompressed: "
        "%zu)",
        static_cast<int>(res.ret), name_.c_str(), compressed_size_,
        uncompressed_size_);
    return std::vector<uint8_t>();
  }

  dec_buf.resize(res.bytes_written);
  PERFETTO_LOG("%p %lu -> %lu, actual=%lu, res=%zu, %d",
               reinterpret_cast<const void*>(data()), compressed_size_,
               uncompressed_size_, dec_buf.size(), res.bytes_written,
               static_cast<int>(res.ret));
  return dec_buf;
}

void ZipFile::DecompressLines(
    std::function<void(std::vector<base::StringView>)> callback) const {
  using ResultCode = GzipDecompressor::ResultCode;

  // TODO common preamble
  GzipDecompressor dec(GzipDecompressor::InputMode::kRawDeflate);
  dec.Feed(data(), compressed_size_);

  static constexpr size_t kBufSize = 16384;
  std::unique_ptr<uint8_t[]> buf(new uint8_t[kBufSize]);
  size_t buf_used = 0;
  GzipDecompressor::Result result;
  std::vector<base::StringView> lines;
  do {
    result = dec.ExtractOutput(buf.get() + buf_used, kBufSize - buf_used);
    if (result.ret == ResultCode::kError || result.bytes_written == 0)
      break;
    buf_used += result.bytes_written;
    PERFETTO_DCHECK(result.bytes_written <= kBufSize);
    PERFETTO_DCHECK(buf_used <= kBufSize);

    lines.clear();
    const char* c = reinterpret_cast<const char*>(buf.get());
    const char* end = c + buf_used;
    const char* line_start = c;
    for (; c < end; ++c) {
      if (*c == '\n') {
        lines.emplace_back(line_start, static_cast<size_t>(c - line_start));
        line_start = c + 1;
      }
    }
    callback(std::move(lines));
    if (line_start < end) {
      size_t partial_line =   static_cast<size_t>(end - line_start);
      memmove(buf.get(), line_start, partial_line);
      buf_used = partial_line;
    }
  } while (result.ret == ResultCode::kOk);
}

const uint8_t* ZipFile::data() const {
  if (!zr_->buf_.IsValid())
    return nullptr;
  return static_cast<const uint8_t*>(zr_->buf_.Get()) + off_;
}

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto
