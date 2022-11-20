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
from enum import auto
from enum import Flag as enum_Flag
import typing


class ColumnType:
  """Test"""


class Int64(ColumnType):
  """Test"""


class Uint32(ColumnType):
  """Test"""


class Int32(ColumnType):
  """Test"""


class String(ColumnType):
  """Test"""


class Optional(ColumnType):
  """Test"""
  inner: ColumnType

  def __init__(self, inner: ColumnType):
    self.inner = inner


class ColumnFlag(enum_Flag):
  """Test"""
  NONE = 0
  SORTED = auto()
  SET_ID = auto()


@dataclass
class Column:
  """Test"""
  name: str
  type: ColumnType
  flags: ColumnFlag = ColumnFlag.NONE
  _is_auto_added_id: bool = False
  _is_auto_added_type: bool = False


@dataclass
class ColumnDoc:
  """Test"""
  doc: str
  joinable: str