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

#include "perfetto/ext/trace_processor/sql_value_ext.h"

namespace perfetto {
namespace trace_processor {

base::Optional<const char*> NullableString(const SqlValue& value) {
  if (value.is_null())
    return base::nullopt;
  PERFETTO_DCHECK(value.type == SqlValue::kString);
  return value.string_value;
}

base::Optional<int64_t> NullableLong(const SqlValue& value) {
  if (value.is_null())
    return base::nullopt;
  PERFETTO_DCHECK(value.type == SqlValue::kLong);
  return value.long_value;
}

base::Optional<double> NullableDouble(const SqlValue& value) {
  if (value.is_null())
    return base::nullopt;
  PERFETTO_DCHECK(value.type == SqlValue::kDouble);
  return value.double_value;
}

base::Optional<const void*> NullableBytes(const SqlValue& value) {
  if (value.is_null())
    return base::nullopt;
  PERFETTO_DCHECK(value.type == SqlValue::kBytes);
  return value.bytes_value;
}

}  // namespace trace_processor
}  // namespace perfetto
