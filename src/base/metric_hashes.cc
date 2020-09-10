// Copyright 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "perfetto/base/metric_hashes.h"

#include <string.h>

#include "perfetto/base/md5.h"
#include "perfetto/base/sys_byteorder.h"

namespace perfetto {
namespace base {

namespace {

// Converts the 8-byte prefix of an MD5 hash into a uint64_t value.
inline uint64_t DigestToUInt64(const ::base::MD5Digest& digest) {
  uint64_t value;
  memcpy(&value, digest.a, sizeof(value));
  return ::base::NetToHost64(value);
}

}  // namespace

uint64_t HashMetricName(const std::string_view& name) {
  ::base::MD5Digest digest;
  MD5Sum(name.data(), name.size(), &digest);
  return DigestToUInt64(digest);
}

}  // namespace base
}  // namespace perfetto
