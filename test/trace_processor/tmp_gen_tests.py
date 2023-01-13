import sys
import os
import json

from collections import defaultdict

ROOT_DIR = os.path.dirname(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.append(os.path.abspath(__file__))

# from python.generators.diff_tests.testing import TestType

HEADER = """#!/usr/bin/env python3
# Copyright (C) 2023 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License a
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.\n"""

IMPORTS = """
from python.generators.diff_tests.testing import Path
from python.generators.diff_tests.testing import TestType
from python.generators.diff_tests.testing import DiffTestBlueprint
from python.generators.diff_tests.testing import DiffTestModule\n\n\n"""


def get_fun_string(params):
  if params['type'] == 'QUERY':
    return f"""
    def test_{params['name']}(self):
      return DiffTestBlueprint(
        type=TestType.{params['type']},
        trace=Path('{params['trace']}'),
        query=Path('{params['query']}'),
        out=Path('{params['out']}'))\n"""
  else:
    return f"""
    def test_{params['name']}(self):
      return DiffTestBlueprint(
        type=TestType.{params['type']},
        trace=Path('{params['trace']}'),
        query='{params['query']}',
        out=Path('{params['out']}'))\n"""


def get_funs_from_index(index_path):
  with open(index_path, 'r') as index_file:
    index_lines = index_file.readlines()

  all_test_params = []
  names = dict()

  for line in index_lines:
    stripped = line.strip()
    if stripped.startswith('#'):
      continue
    elif not stripped:
      continue

    trace, query, out = stripped.split(' ')
    if query.endswith('.sql'):
      type = 'QUERY'
    else:
      type = 'METRIC'

    name = out.split('.')[0].replace('-', '_')
    if name in names:
      names[name] += 1
      print(f"Index path: {index_path}, dup name: {name}, times: {names[name]}")
      name = f"{name}_{names[name]}"
    else:
      names[name] = 1

    all_test_params.append(
        dict(name=name, type=type, trace=trace, query=query, out=out))

  return [get_fun_string(params) for params in all_test_params]


def main():
  all_tests = {}
  with open('include_index', 'r') as include_file:
    for index_relpath in include_file.readlines():
      stripped_ind_path = index_relpath.strip()
      tests_in_index = get_funs_from_index(stripped_ind_path)
      all_tests[stripped_ind_path] = tests_in_index

  for ind_path, tests in all_tests.items():
    test_name = ind_path.rsplit("/")[0].capitalize()
    with open(ind_path + ".py", "w") as index_py:
      index_py.write(HEADER)
      index_py.write(IMPORTS)
      index_py.write(f"class DiffTestModule_{test_name}(DiffTestModule):\n")
      for test in tests:
        index_py.write(test)

  with open('include_index.py', 'w') as f:
    f.write(HEADER)
    f.write("from typing import List\n")
    f.write("from python.generators.diff_tests import testing\n\n\n")

    dir_names = []
    for ind_path in all_tests:
      dir_name = ind_path.rsplit('/')[0]
      dir_names.append(dir_name)
      mod_name = ind_path.replace('/', '.')
      test_name = f"DiffTestModule_{dir_name.capitalize()}"
      f.write(f"from {mod_name} import {test_name}\n")

    f.write("\n")
    f.write(
        "def fetch_all_diff_tests(include_index_path: str) -> List['testing.DiffTest']:\n"
        "  diff_tests = []\n")

    for name in dir_names:
      f.write(
          f"  diff_tests.extend(DiffTestModule_{name.capitalize()}(include_index_path, '{name}').fetch_diff_tests())\n"
      )

    f.write(f"  return diff_tests")


if __name__ == '__main__':
  sys.exit(main())