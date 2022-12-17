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
import json
import os
import runpy
import sys
from typing import Any
from typing import Dict
from typing import List
from typing import Optional
from typing import Union

# Allow importing of root-relative modules.
ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.append(os.path.join(ROOT_DIR))

from python.generators.trace_processor_table.public import Column
from python.generators.trace_processor_table.public import ColumnDoc
from python.generators.trace_processor_table.public import Table
import python.generators.trace_processor_table.util as util


def column_doc(table: Table, col: Column,
               doc: Union[ColumnDoc, str]) -> Optional[Dict[str, Any]]:
  is_skippable_col = col._is_auto_added_id or col._is_auto_added_type
  if table.tabledoc.skip_id_and_type and is_skippable_col:
    return None

  comment = doc
  joinable = (None, None)
  if isinstance(doc, ColumnDoc):
    comment = doc.doc
    if doc.joinable:
      joinable = doc.joinable.split('.')

  parsed_type = util.parse_type(table, col.type)
  docs_type = parsed_type.cpp_type
  if docs_type == 'StringPool::Id':
    docs_type = 'string'

  ref_class_name = None
  if parsed_type.id_table and not col._is_auto_added_id:
    id_table_name = util.public_sql_name_for_table(parsed_type.id_table)
    joinable = (id_table_name, "id")
    ref_class_name = parsed_type.id_table.class_name

  return {
      'name': col.name,
      'type': docs_type,
      'comment': comment,
      'optional': parsed_type.is_optional,
      'refTableCppName': ref_class_name,
      'joinTable': joinable[0],
      'joinCol': joinable[1],
  }


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--out', required=True)
  parser.add_argument('inputs', nargs='*')
  args = parser.parse_args()

  tables: List[Table] = []
  for in_path in args.inputs:
    for table in runpy.run_path(in_path)['ALL_TABLES']:
      tables.append(util.augment_table_with_auto_cols(table))

  table_docs = []
  for table in tables:
    doc = table.tabledoc
    cols = [column_doc(table, c, doc.columns[c.name]) for c in table.columns]
    table_docs.append({
        'name': util.public_sql_name_for_table(table),
        'cppClassName': table.class_name,
        'defMacro': table.class_name,
        'comment': doc.doc,
        'parent': None,
        'parentDefName': '',
        'tablegroup': doc.group,
        'cols': [c for c in cols if c]
    })

  with open(args.out, 'w') as out:
    json.dump(table_docs, out, indent=2)
    out.write('\n')


if __name__ == '__main__':
  exit(main())
