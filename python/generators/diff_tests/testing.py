#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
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

import inspect
import os
from dataclasses import dataclass
from typing import Dict, List, Union
from enum import Enum


class TestType(Enum):
  QUERIES = 1
  METRICS = 2


@dataclass
class FileParam:
  filename: str


@dataclass
class TestParams:
  trace: Union[str, 'FileParam']
  query: Union[str, 'FileParam']
  out: Union[str, 'FileParam']

  def is_trace_file(self):
    return type(self.trace) is FileParam

  def is_query_file(self):
    return type(self.query) is FileParam

  def is_out_file(self):
    return type(self.out) is FileParam


class ParametrizedTest:

  def __init__(self, name: str, params: TestParams, index_dir) -> None:
    self.name = name
    self.params = params

    if params.is_query_file():
      if params.query.filename.endswith('.sql'):
        self.type = TestType.QUERIES
        self.query_path = os.path.abspath(
            os.path.join(index_dir, params.query.filename))
      else:
        self.type = TestType.METRICS
        self.query_path = params.query.filename
    else:
      self.type = TestType.METRICS
      self.query_path = None

    if params.is_trace_file():
      self.trace_path = os.path.abspath(
          os.path.join(index_dir, params.trace.filename))
    else:
      self.trace_path = None

    if params.is_out_file():
      self.expected_path = os.path.abspath(
          os.path.join(index_dir, params.out.filename))
    else:
      self.expected_path = None


class Test:

  def __init__(
      self,
      include_index_dir,
      dir_name,
  ) -> None:
    self.dir_name = dir_name
    self.index_dir = os.path.join(include_index_dir, dir_name)

  def fetch_tests_params(self) -> List['ParametrizedTest']:
    attrs = (getattr(self, name) for name in dir(self))
    methods = filter(inspect.ismethod, attrs)
    return [
        ParametrizedTest(f"{self.dir_name}:{method.__name__}", method(),
                         self.index_dir)
        for method in methods
        if method.__name__.startswith('test_')
    ]
