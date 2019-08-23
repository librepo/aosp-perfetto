/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_TABLES_MACROS_H_
#define SRC_TRACE_PROCESSOR_TABLES_MACROS_H_

#include "src/trace_processor/tables/macros_internal.h"

namespace perfetto {
namespace trace_processor {

// Macro used to define a "derived" table.
//
// This macro takes three arguments: the first is an opaque token which should
// be the first argument of the table defintion. The second is the class name
// of this table. The third is the definition of the parent table.
//
// See documentation on PERFETTO_TP_TABLE on how to use this macro.
#define PERFETTO_TP_DERIVED_TABLE(ctx, name, DEFN) ctx(name, DEFN)

// Macro used to define a "root" table.
//
// This macro takes two arguments: the first is an opaque token which should
// be the first argument of the table defintion. The second is the class name
// of this table.
//
// Generally you do not want this macro; consider using
// PERFETTO_TP_DERIVED_TABLE with a suitable parent instead.
//
// See documentation on PERFETTO_TP_TABLE on how to use this macro.
#define PERFETTO_TP_ROOT_TABLE(ctx, name) \
  PERFETTO_TP_DERIVED_TABLE(ctx, name, PERFETTO_TP_ROOT_TABLE_PARENT_DEFN)

// The macro used to define storage backed tables.
//
// This macro takes one argument: the full definition of the table which is
// itself a macro defined in a specific way. See the usage below for details
// of how the table should be defined.
//
// Usage:
// This macro has two different invocation patterns depending on whether you
// are defining a root table or a derived table. If you're not sure which
// one you need, you probably want a derived table; root tables should only
// be introduced after careful consideration.
//
// Derived tables (more common):
// Suppose we want to derive a table called "ChildTable" which inherits all
// columns from "ParentTable" with ParentTable's definition macro being
// PERFETTO_TP_PARENT_DEFN. ChildTable's columns will be int64_t x, int64_t y
// and uint32_t z.
//
// Then, we would invoke the macro as follows:
// #define PERFETTO_TP_CHILD_DEFN(ctx, C) \
//   PERFETTO_TP_DERIVED_TABLE(ctx, ChildTable, PERFETTO_TP_PARENT_DEFN) \
//   C(int64_t, x)  \
//   C(int64_t, y)  \
//   C(uint32_t, z)
// PERFETTO_TP_TABLE(PERFETTO_TP_CHILD_DEFN);
//
// Root tables:
// Suppose we want to derive a root table called "RootTable" with columns
// int64_t a and uint16_t b.
//
// Then we would invoke the macro as follows:
// #define PERFETTO_TP_ROOT_DEFN(ctx, C) \
//   PERFETTO_TP_ROOT_TABLE(ctx, RootTable) \
//   C(int64_t, a)  \
//   C(uint16_t, b)
//
// Definition maco:
// The definition is a function macro taking two arguments:
// 1. ctx, an opaque token which should be passed to PERFETTO_TP_DERIVED_TABLE
//    or PERFETTO_TP_ROOT_TABLE along with the relevant info about the table.
// 2. C, a function macro taking two parameters: a) the type of a column
//    b) the name of a column. This macro should be invoked as many times as
//    there are columns in the table with the information about them.
#define PERFETTO_TP_TABLE(DEFN)                             \
  PERFETTO_TP_TABLE_INTERNAL(PERFETTO_TP_TABLE_CLASS(DEFN), \
                             PERFETTO_TP_PARENT_CLASS(DEFN), DEFN)

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_MACROS_H_
