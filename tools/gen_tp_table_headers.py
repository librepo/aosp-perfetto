#!/usr/bin/env python3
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

import argparse
from dataclasses import dataclass, field
import os
import runpy
import sys
import types

# Allow importing of root-relative modules.
ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.append(os.path.join(ROOT_DIR))

from python.generators.table_header.gen import generate_header
from python.generators.table_header.table import Table
from python.generators.table_header.util import find_header_deps
from python.generators.table_header.util import normalize_tables
from python.generators.table_header.util import topological_sort_tables


@dataclass
class GeneratorArg:
  in_path: str
  out_path: str
  tables: list[Table]


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--gen-dir')
  parser.add_argument('--inputs', required=True, nargs='*')
  parser.add_argument('--outputs', required=True, nargs='*')
  args = parser.parse_args()

  gen_args = []
  header_for_table_class_name = {}
  for (in_path, out_path) in zip(args.inputs, args.outputs):
    tables: list[Table] = normalize_tables(
        runpy.run_path(in_path)['ALL_TABLES'])
    gen_args.append(GeneratorArg(in_path, out_path, tables))
    for t in tables:
      header_for_table_class_name[t.class_name] = out_path

  for arg in gen_args:
    deps = find_header_deps(arg.out_path, arg.tables,
                            header_for_table_class_name)
    sorted_tables = topological_sort_tables(arg.tables)

    if args.gen_dir:
      deps = [os.path.relpath(d, args.gen_dir) for d in deps]

    with open(arg.out_path, 'w') as out:
      rel_out_path = os.path.relpath(arg.out_path, args.gen_dir)
      out.write(generate_header(rel_out_path, sorted_tables, deps))
      out.write('\n')


if __name__ == '__main__':
  exit(main())
