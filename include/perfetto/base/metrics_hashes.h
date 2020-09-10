// Copyright 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef INCLUDE_PERFETTO_BASE_METRICS_HASHES_H_
#define INCLUDE_PERFETTO_BASE_METRICS_HASHES_H_

#include <stdint.h>
#include <string>

#include "perfetto/base/base_export.h"

namespace perfetto {
namespace base {

// Computes a uint64_t hash of a given string based on its MD5 hash. Suitable
// for metric names.
BASE_EXPORT uint64_t HashMetricName(const std::string_view& name);

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_BASE_METRICS_HASHES_H_
