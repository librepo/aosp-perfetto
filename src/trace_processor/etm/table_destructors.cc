/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/etm/etm_tables_py.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

EtmV4ConfigurationTable::~EtmV4ConfigurationTable() = default;
EtmV4SyncPointTable::~EtmV4SyncPointTable() = default;
EtmV4StreamTable::~EtmV4StreamTable() = default;
EtmV4TraceTable::~EtmV4TraceTable() = default;

}  // namespace tables

}  // namespace trace_processor
}  // namespace perfetto
