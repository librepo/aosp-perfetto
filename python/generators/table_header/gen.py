# Copyright (C) 2022 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from dataclasses import dataclass
import string
import re

from python.generators.table_header.column import Column
from python.generators.table_header.column import ColumnFlag
from python.generators.table_header.column import ColumnType
from python.generators.table_header.column import Int64
from python.generators.table_header.column import Uint32
from python.generators.table_header.column import Int32
from python.generators.table_header.column import Optional
from python.generators.table_header.column import String
from python.generators.table_header.table import Table
from python.generators.table_header.table import TableId
from python.generators.table_header.table import SelfTableId


def _to_cpp_type(table: Table,
                 c: ColumnType,
                 override_process_thread: bool = True) -> str:
  if isinstance(c, Int64):
    return 'int64_t'
  if isinstance(c, Int32):
    return 'int32_t'
  if isinstance(c, Uint32):
    return 'uint32_t'
  if isinstance(c, Optional):
    return f"base::Optional<{_to_cpp_type(table, c.inner)}>"
  if isinstance(c, String):
    return f'StringPool::Id'
  if isinstance(c, SelfTableId):
    if override_process_thread:
      if table.class_name == 'ThreadTable':
        return 'uint32_t'
      if table.class_name == 'ProcessTable':
        return 'uint32_t'
    return f'Id'
  if isinstance(c, TableId):
    if override_process_thread:
      if c.table.class_name == 'ThreadTable':
        return 'uint32_t'
      if c.table.class_name == 'ProcessTable':
        return 'uint32_t'
    return f'{c.table.class_name}::Id'
  raise Exception(f'Unknown type {c}')


def to_typed_column_type(table: Table, c: Column) -> str:
  if c._is_auto_added_id:
    return f'IdColumn<{_to_cpp_type(table, c.type, False)}>'
  return f'TypedColumn<{_to_cpp_type(table, c.type)}>'


def _to_cpp_flags(c: ColumnFlag) -> str:
  assert (c != ColumnFlag.NONE)
  flags = []
  if ColumnFlag.SORTED in c:
    flags.append('ColumnFlag::kSorted')
  if ColumnFlag.SET_ID in c:
    flags.append('ColumnFlag::kSetId')
  return ' | '.join(flags)


class TableGenerator(object):
  table: Table

  def __init__(self, table: Table):
    self.table = table
    self.table_name = table.class_name

  def _foreach_enum_col(self, fn, delimiter='\n') -> str:
    return delimiter.join(
        fn(i, c).lstrip('\n').rstrip()
        for (i, c) in enumerate(self.table.columns)).strip()

  def _foreach_col(self, fn, delimiter='\n', include_id=True,
                   include_type=True) -> str:
    return delimiter.join(
        fn(c).lstrip('\n').rstrip()
        for c in self.table.columns
        if (include_id or not c._is_auto_added_id) and
        (include_type or not c._is_auto_added_type)).strip()

  def _foreach_col_no_id(self, fn, delimiter='\n') -> str:
    return self._foreach_col(fn, delimiter, False, True)

  def _foreach_col_no_auto(self, fn, delimiter='\n') -> str:
    return self._foreach_col(fn, delimiter, False, False)

  def _id_defn(self) -> str:
    return '''
  struct Id : public BaseId {
    Id() = default;
    explicit constexpr Id(uint32_t v) : BaseId(v) {}
  };
  static_assert(std::is_trivially_destructible<Id>::value,
                "Inheritance used without trivial destruction");
    '''

  def _colindex(self, i: int, c: Column) -> str:
    return f'    static constexpr uint32_t {c.name} = {i};'

  def _coltype_enum(self, c: Column) -> str:
    return f'    using {c.name} = {to_typed_column_type(self.table, c)};'

  def _row_field(self, c: Column) -> str:
    return f'    {_to_cpp_type(self.table, c.type)} {c.name};'

  def _row_param(self, c: Column) -> str:
    return f'{_to_cpp_type(self.table, c.type)} in_{c.name} = {{}}'

  def _row_initializer(self, c: Column) -> str:
    return f'{c.name}(std::move(in_{c.name}))'

  def _row_struct(self) -> str:
    param = self._foreach_col_no_auto(self._row_param, delimiter=',\n        ')
    row_init = self._foreach_col_no_auto(
        self._row_initializer, delimiter=',\n          ')
    return f'''
  struct Row : public macros_internal::RootParentTable::Row {{
    Row({param})
        : macros_internal::RootParentTable::Row(nullptr),
          {row_init} {{
      type_ = "{self.table_name}";
    }}
    {self._foreach_col_no_auto(self._row_field)}
  }};
    '''

  def _flag(self, c: Column) -> str:
    default = f'ColumnType::{c.name}::default_flags()'
    if c.flags == ColumnFlag.NONE:
      flags = default
    else:
      flags = f'static_cast<uint32_t>({_to_cpp_flags(c.flags)}) | {default}'
    return f'''
  static constexpr uint32_t {c.name}_flags() {{
    return {flags};
  }}
    '''

  def _storage_init(self, c: Column) -> str:
    dense = f'({c.name}_flags() & Column::Flag::kDense) != 0'
    storage = f'ColumnStorage<ColumnType::{c.name}::stored_type>'
    return f'''{c.name}_({storage}::Create<
              {dense}>())'''

  def _column_init(self, c: Column) -> str:
    return f'''
    columns_.emplace_back("{c.name}", &{c.name}_, {c.name}_flags(), this,
                          static_cast<uint32_t>(columns_.size()),
                          overlay_count);
    '''

  def _constructor(self) -> str:
    col_init = self._foreach_col_no_auto(
        self._storage_init, delimiter=',\n        ')
    return f'''
  explicit {self.table_name}(StringPool* pool)
      : macros_internal::MacroTable(pool, nullptr),
        {col_init} {{
    uint32_t overlay_count = static_cast<uint32_t>(overlays_.size()) - 1;
    {self._foreach_col_no_auto(self._column_init)}
  }}
    '''

  def _shrink_to_fit(self, c: Column) -> str:
    return f'    {c.name}_.ShrinkToFit();'

  def _append(self, c: Column) -> str:
    return f'    mutable_{c.name}()->Append(std::move(row.{c.name}));'

  def _accessor(self, c: Column) -> str:
    inner = f'columns_[ColumnIndex::{c.name}]'
    return f'''
  const {to_typed_column_type(self.table, c)}& {c.name}() const {{
    return static_cast<const ColumnType::{c.name}&>({inner});
  }}
  '''

  def _mutable_accessor(self, c: Column) -> str:
    return f'''
  {to_typed_column_type(self.table, c)}* mutable_{c.name}() {{
    return static_cast<ColumnType::{c.name}*>(&columns_[ColumnIndex::{c.name}]);
  }}
  '''

  def _storage(self, c: Column) -> str:
    return f'  ColumnStorage<ColumnType::{c.name}::stored_type> {c.name}_;'

  def generate_header(self) -> str:
    return f'''
class {self.table_name} : public macros_internal::MacroTable {{
 public:
  {self._id_defn().lstrip()}
  struct ColumnIndex {{
    {self._foreach_enum_col(self._colindex)}
  }};
  struct ColumnType {{
    {self._foreach_col(self._coltype_enum)}
  }};
  {self._row_struct().strip()}
  struct IdAndRow {{
    uint32_t row;
  }};

  static constexpr uint32_t id_flags() {{ return Column::kIdFlags; }}
  {self._foreach_col_no_id(self._flag)}

  {self._constructor().strip()}
  ~{self.table_name}() override;

  static const char* Name() {{ return "{self.table.sql_name}"; }}

  void ShrinkToFit() {{
    {self._foreach_col_no_id(self._shrink_to_fit)}
  }}

  IdAndRow Insert(const Row& row) {{
    uint32_t row_number = row_count();
    type_.Append(string_pool_->InternString(row.type()));
    {self._foreach_col_no_auto(self._append)}
    UpdateSelfOverlayAfterInsert();
    return IdAndRow{{row_number}};
  }}

  {self._foreach_col(self._accessor)}

  {self._foreach_col_no_auto(self._mutable_accessor)}

 private:
  {self._foreach_col_no_auto(self._storage)}
}};
  '''.strip('\n')


def generate_header(path: str, tables: list[Table],
                    header_deps: list[str]) -> str:
  ifdef_guard = re.sub(r'[^a-zA-Z0-9_-]', '_', path.upper()) + '_'
  tables_str = '\n\n'.join(
      [TableGenerator(t).generate_header() for t in tables])
  header_deps_str = '\n'.join([f'#include "{h}"' for h in header_deps])

  return f'''
#ifndef {ifdef_guard}
#define {ifdef_guard}

#include "src/trace_processor/tables/macros.h"

{header_deps_str}

namespace perfetto {{
namespace trace_processor {{
namespace tables {{

{tables_str.strip()}

}}  // namespace tables
}}  // namespace trace_processor
}}  // namespace perfetto

#endif  // {ifdef_guard}
  '''.strip()
