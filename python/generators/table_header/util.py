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

from typing import Optional as typing_Opt

from python.generators.table_header.column import Column
from python.generators.table_header.column import ColumnFlag
from python.generators.table_header.column import ColumnType
from python.generators.table_header.column import String
from python.generators.table_header.column import Optional
from python.generators.table_header.table import SelfTableId
from python.generators.table_header.table import Table
from python.generators.table_header.table import TableId


def _get_class_from_id_type(col_type: ColumnType) -> typing_Opt[str]:
  if isinstance(col_type, TableId):
    return col_type.table.class_name
  if isinstance(col_type, Optional):
    return _get_class_from_id_type(col_type.inner)
  return None


def find_header_deps(out_path: str, tables: list[Table],
                     header_for_table_class_name: dict[str, str]) -> set[str]:
  deps = set()
  for table in tables:
    for c in table.columns:
      id_class_name = _get_class_from_id_type(c.type)
      if id_class_name:
        deps.add(header_for_table_class_name[id_class_name])
  if out_path in deps:
    deps.remove(out_path)
  return deps


def topological_sort_tables(tables: list[Table]) -> list[Table]:
  tables_by_name: dict[str, Table] = dict((t.class_name, t) for t in tables)
  visited: set[str] = set()
  result: list[Table] = []

  def dfs(table_class_name: str):
    table = tables_by_name.get(table_class_name)
    if not table or table.class_name in visited:
      return
    visited.add(table.class_name)

    for c in table.columns:
      id_class_name = _get_class_from_id_type(c.type)
      if id_class_name:
        dfs(id_class_name)
    result.append(table)

  for table in tables:
    dfs(table.class_name)
  return result


def normalize_tables(tables: list[Table]) -> list[Table]:
  for table in tables:
    table.columns = [
        Column('id', SelfTableId(), _is_auto_added_id=True),
        Column('type', String(), _is_auto_added_type=True),
    ] + table.columns
  # TODO(lalitm): tabledoc normalization.
  return tables
