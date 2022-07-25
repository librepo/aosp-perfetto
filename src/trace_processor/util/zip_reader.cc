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

#include "perfetto/base/build_config.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"
#include "src/trace_processor/util/gzip_utils.h"
#include "src/trace_processor/util/streaming_line_reader.h"

#if PERFETTO_BUILDFLAG(PERFETTO_ZLIB)
#include <zlib.h>  // For crc32().
#endif

namespace perfetto {
namespace trace_processor {
namespace util {

namespace {

const uint16_t kNoCompression = 0;
const uint16_t kDeflate = 8;
const uint32_t kFileHeaderSig = 0x04034b50;
const uint32_t kCentralDirectorySig = 0x02014b50;

template <typename T>
T BRead(const uint8_t** ptr) {
  T res{};
  memcpy(base::AssumeLittleEndian(&res), *ptr, sizeof(T));
  *ptr += sizeof(T);
  return res;
}

// Returns a 64-bit version of time_t, that is, the num seconds since the Epoch.
uint64_t ParseDosTime(uint16_t mdate, uint16_t mtime) {
  // Date: 7 bits year, 4 bits month, 5 bits day.
  // Time: 5 bits hour, 6 bits minute, 5 bits second.
  struct tm mdt {};
  // As per man 3 mktime, `tm_year` is relative to 1900 not Epoch. Go figure.
  mdt.tm_year = 1980 + (mdate >> (16 - 7)) - 1900;
  mdt.tm_mon = (mdate >> (16 - 7 - 4)) & 0x0f;
  mdt.tm_mday = mdate & 0x1f;
  mdt.tm_hour = mtime >> (16 - 5);
  mdt.tm_min = (mtime >> (16 - 5 - 6)) & 0x3f;
  mdt.tm_sec = mtime & 0x1f;
  return static_cast<uint64_t>(mktime(&mdt));
}

#if PERFETTO_BUILDFLAG(PERFETTO_ZLIB)
uint32_t Crc32(const uint8_t* data, size_t len) {
  return static_cast<uint32_t>(
      crc32(0u, reinterpret_cast<const Bytef*>(data), static_cast<uInt>(len)));
}
#endif

}  // namespace

ZipReader::ZipReader() = default;
ZipReader::~ZipReader() = default;

void ZipReader::Push(const void* initial_data, size_t initial_len) {
  const uint8_t* input = static_cast<const uint8_t*>(initial_data);
  const uint8_t* input_end = input + initial_len;
  auto input_avail = [&] { return static_cast<size_t>(input_end - input); };

  while (input < input_end) {
    ZipFile& f = cur_file_;

    if (f.hdr_.raw_size_ < kZipFileHdrSize) {
      size_t copy_size =
          std::min(input_avail(), kZipFileHdrSize - f.hdr_.raw_size_);
      memcpy(&f.hdr_.raw_[f.hdr_.raw_size_], input, copy_size);
      f.hdr_.raw_size_ += copy_size;
      input += copy_size;
      continue;
    }
    if (!f.hdr_.header_parsed_) {
      f.hdr_.header_parsed_ = true;
      const uint8_t* raw_hdr = &f.hdr_.raw_[0];
      const auto signature = BRead<uint32_t>(&raw_hdr);
      if (signature == kCentralDirectorySig) {
        // We reached the central directory at the end of file.
        // We don't make any use here of the central directory, so we just
        // ignore everything else after this point.
        // Here we abuse the ZipFile class a bit. The Central Directory header
        // has a different layout. The first 4 bytes (signature) match, the rest
        // don't but the sizeof(central dir) is >> sizeof(file header) so we are
        // fine.
        f.ignore_bytes_after_fname_ = std::numeric_limits<size_t>::max();
        input = input_end;
        break;
      }

      const auto version = BRead<uint16_t>(&raw_hdr);
      const auto flags = BRead<uint16_t>(&raw_hdr);
      const auto compression = BRead<uint16_t>(&raw_hdr);
      const auto mtime = BRead<uint16_t>(&raw_hdr);
      const auto mdate = BRead<uint16_t>(&raw_hdr);
      const auto crc32 = BRead<uint32_t>(&raw_hdr);
      const auto compressed_size = BRead<uint32_t>(&raw_hdr);
      const auto uncompressed_size = BRead<uint32_t>(&raw_hdr);
      const auto fname_len = BRead<uint16_t>(&raw_hdr);
      const auto extra_field_len = BRead<uint16_t>(&raw_hdr);

      PERFETTO_CHECK(signature == kFileHeaderSig);
      PERFETTO_CHECK(version == 0);
      PERFETTO_CHECK(flags == 0);

      f.compressed_data_.reset(new uint8_t[compressed_size]);
      f.hdr_.mtime_ = ParseDosTime(mdate, mtime);
      f.hdr_.compression_ = compression;
      f.hdr_.uncompressed_size_ = uncompressed_size;
      f.hdr_.compressed_size_ = compressed_size;
      f.hdr_.name_len_ = fname_len;
      f.hdr_.crc32_ = crc32;
      f.ignore_bytes_after_fname_ = extra_field_len;
    }

    if (f.hdr_.name_.size() < f.hdr_.name_len_) {
      size_t name_left = f.hdr_.name_len_ - f.hdr_.name_.size();
      size_t copy_size = std::min(name_left, input_avail());
      f.hdr_.name_.append(reinterpret_cast<const char*>(input), copy_size);
      input += copy_size;
      continue;
    }
    if (f.ignore_bytes_after_fname_ > 0) {
      size_t skip_size = std::min(input_avail(), f.ignore_bytes_after_fname_);
      f.ignore_bytes_after_fname_ -= skip_size;
      input += skip_size;
      continue;
    }
    if (f.compressed_data_written_ < f.hdr_.compressed_size_) {
      size_t bytes_left = f.hdr_.compressed_size_ - f.compressed_data_written_;
      size_t copy_size = std::min(bytes_left, input_avail());
      memcpy(&f.compressed_data_[f.compressed_data_written_], input, copy_size);
      f.compressed_data_written_ += copy_size;
      input += copy_size;
      continue;
    }

    // We have accumulated the whole header, file name and compressed payload.
    PERFETTO_DCHECK(f.hdr_.raw_size_ == kZipFileHdrSize);
    PERFETTO_DCHECK(f.hdr_.name_.size() == f.hdr_.name_len_);
    PERFETTO_DCHECK(f.compressed_data_written_ == f.hdr_.compressed_size_);

    files_.emplace_back(std::move(f));
    f = ZipFile();
    // TODO(primiano): handle data descriptor and zip64. DNS
    continue;
  }  // while (input < input_end)

  // At this point we must have consumed all input.
  PERFETTO_DCHECK(input_avail() == 0);
}

ZipFile::ZipFile() = default;
ZipFile::~ZipFile() = default;

ZipFile::ZipFile(ZipFile&& other) noexcept {
  hdr_ = std::move(other.hdr_);
  compressed_data_ = std::move(other.compressed_data_);
  compressed_data_written_ = other.compressed_data_written_;
  ignore_bytes_after_fname_ = other.ignore_bytes_after_fname_;
  new (&other) ZipFile();
}

ZipFile& ZipFile::operator=(ZipFile&& other) noexcept {
  this->~ZipFile();
  new (this) ZipFile(std::move(other));
  return *this;
}

std::vector<uint8_t> ZipFile::Decompress(bool check_crc32) const {
  PERFETTO_CHECK(compressed_data_written_ == hdr_.compressed_size_);
  PERFETTO_CHECK(compressed_data_);

  if (hdr_.compression_ == kNoCompression) {
    PERFETTO_CHECK(hdr_.compressed_size_ == hdr_.uncompressed_size_);
    const uint8_t* compr_data = compressed_data_.get();
    return std::vector<uint8_t>(compr_data, compr_data + hdr_.compressed_size_);
  }

  if (hdr_.compression_ != kDeflate) {
    PERFETTO_ELOG("Zip compression mode not supported (%u)", hdr_.compression_);
    return std::vector<uint8_t>();
  }

  if (!IsGzipSupported()) {
    PERFETTO_ELOG(
        "Cannot open zip file. Gzip is not enabled in the current build");
    return std::vector<uint8_t>();
  }

  // Don't bother decompressing empty files.
  if (hdr_.uncompressed_size_ == 0)
    return std::vector<uint8_t>();

  GzipDecompressor dec(GzipDecompressor::InputMode::kRawDeflate);
  dec.Feed(compressed_data_.get(), hdr_.compressed_size_);

  std::vector<uint8_t> dec_buf;
  dec_buf.resize(hdr_.uncompressed_size_);
  auto res = dec.ExtractOutput(dec_buf.data(), dec_buf.size());
  if (res.ret != GzipDecompressor::ResultCode::kEof) {
    PERFETTO_ELOG(
        "Zip decompression error (%d) on %s (compressed: %zu, uncompressed: "
        "%zu)",
        static_cast<int>(res.ret), hdr_.name_.c_str(), hdr_.compressed_size_,
        hdr_.uncompressed_size_);
    return std::vector<uint8_t>();
  }

  dec_buf.resize(res.bytes_written);

  if (check_crc32) {
#if PERFETTO_BUILDFLAG(PERFETTO_ZLIB)
    uint32_t actual_crc32 = Crc32(dec_buf.data(), dec_buf.size());
    if (actual_crc32 != hdr_.crc32_) {
      PERFETTO_ELOG("Zip CRC32 failure on %s (actual: %x, expected: %x)",
                    hdr_.name_.c_str(), actual_crc32, hdr_.crc32_);
      return std::vector<uint8_t>();
    }
#endif
  }

  return dec_buf;
}

void ZipFile::DecompressLines(LinesCallback callback) const {
  using ResultCode = GzipDecompressor::ResultCode;

  // TODO common preamble
  StreamingLineReader line_reader(callback);
  GzipDecompressor dec(GzipDecompressor::InputMode::kRawDeflate);
  dec.Feed(compressed_data_.get(), hdr_.compressed_size_);

  static constexpr size_t kBufSize = 32768;
  GzipDecompressor::Result result;
  do {
    char* wptr = line_reader.BeginWrite(kBufSize);
    result = dec.ExtractOutput(reinterpret_cast<uint8_t*>(wptr), kBufSize);
    if (result.ret == ResultCode::kError || result.bytes_written == 0)
      break;
    PERFETTO_DCHECK(result.bytes_written <= kBufSize);
    line_reader.EndWrite(result.bytes_written);
  } while (result.ret == ResultCode::kOk);
}

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto
