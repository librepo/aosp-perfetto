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

from __future__ import annotations

from dataclasses import dataclass, field
from typing import NamedTuple
from typing import Optional

from python.generators.table_header.column import Column
from python.generators.table_header.column import ColumnDoc
from python.generators.table_header.column import ColumnType


class TableId(ColumnType):
  """Test"""
  table: Table

  def __init__(self, table: Table):
    self.table = table


class SelfTableId(ColumnType):
  """Test"""


@dataclass
class TableDoc:
  table: str
  table_name: str
  columns: dict[str, ColumnDoc]


class Joinable:
  table: Table
  column: str


@dataclass
class Table:
  """Test"""
  class_name: str
  sql_name: str
  columns: list[Column]
  tabledoc: Documentation
