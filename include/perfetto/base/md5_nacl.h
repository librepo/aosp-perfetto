// Copyright (c) 2019 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef INCLUDE_PERFETTO_BASE_MD5_NACL_H_
#define INCLUDE_PERFETTO_BASE_MD5_NACL_H_

#include <stdint.h>

namespace perfetto {
namespace base {

// The output of an MD5 operation.
struct MD5Digest {
  uint8_t a[16];
};

// Used for storing intermediate data during an MD5 computation. Callers
// should not access the data.
typedef char MD5Context[88];

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_BASE_MD5_NACL_H_
