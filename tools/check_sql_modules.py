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

# This tool checks that every create (table|view) without prefix
# 'internal_' is documented with proper schema.

from __future__ import absolute_import
from __future__ import division
from __future__ import print_function

import os
import re
import sys
from sql_modules_utils import *
from typing import Union

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class TableViewDocs:

  def __init__(self, name: str, desc: list, columns: list, path: str):
    self.name = name
    self.desc = desc
    self.columns = columns
    self.path = path

  @staticmethod
  def create_from_comment(path: str, comment: list, module: str,
                          matches: tuple) -> tuple["TableViewDocs", list[str]]:
    obj_type, name = matches[:2]
    if re.match(r'^internal_.*', name):
      return None, []

    errors = validate_name(name, module)
    col_start = 0
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == '--':
        continue

      m = re.match(typed_comment_pattern(), line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == 'column':
        col_start = i
        continue

    if col_start == 0:
      errors.append(f"No columns for {obj_type}.\n"
                    f"'{name}' in {path}:\n'{line}'\n")
      return None, errors

    return TableViewDocs(name, comment[:col_start], comment[col_start:],
                         path), errors

  def check_comment(self) -> list[str]:
    errors = validate_desc(self)
    errors += validate_columns(self)
    return errors


class FunctionDocs:

  def __init__(self, path: str, code_data: dict, module: str, name: str,
               desc: str, args: list, ret: list):
    self.path = path
    self.code_data = code_data
    self.module = module
    self.name = name
    self.desc = desc
    self.args = args
    self.ret = ret

  @staticmethod
  def create_from_comment(path: str, comment: list, module: str,
                          matches: tuple) -> tuple["FunctionDocs", list[str]]:
    name, args, ret, sql = matches
    if re.match(r'^INTERNAL_.*', name):
      return None, []

    errors = validate_name(name, module, upper=True)
    start_args, start_ret = 0, 0
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == '--':
        continue

      m = re.match(typed_comment_pattern(), line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == 'arg' and start_args == 0:
        start_args = i
        continue

      if line_type == 'ret' and start_ret == 0:
        start_ret = i
        continue

    if start_ret == 0 or start_args == 0:
      errors.append(f"Function requires 'arg' and 'ret' comments.\n"
                    f"'{name}' in {path}:\n'{line}'\n")
      return None, errors

    args_dict, parse_errors = parse_args(args)
    code_data = dict(name=name, args=args_dict, ret=ret, sql=sql)
    return FunctionDocs(path, code_data, module, name, comment[:start_args],
                        comment[start_args:start_ret],
                        comment[start_ret:]), errors + parse_errors

  def check_comment(self) -> list[str]:
    errors = validate_desc(self)
    errors += validate_args(self)
    errors += validate_ret(self)
    return errors


class ViewFunctionDocs:

  def __init__(self, path: str, code_data: str, module: str, name: str,
               desc: list[str], args: list[str], columns: list[str]):
    self.path = path
    self.code_data = code_data
    self.module = module
    self.name = name
    self.desc = desc
    self.args = args
    self.columns = columns

  @staticmethod
  def create_from_comment(path: str, comment: list, module: str, matches: tuple
                         ) -> tuple["ViewFunctionDocs", list[str]]:
    name, args, columns, sql = matches
    if re.match(r'^INTERNAL_.*', name):
      return None, []

    errors = validate_name(name, module, upper=True)
    start_args, start_cols = 0, 0
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == '--':
        continue

      m = re.match(typed_comment_pattern(), line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == 'arg' and start_args == 0:
        start_args = i
        continue

      if line_type == 'column' and start_cols == 0:
        start_cols = i
        continue

    if start_cols == 0 or start_args == 0:
      errors.append(f"Function requires 'arg' and 'column' comments.\n"
                    f"'{name}' in {path}:\n'{line}'\n")
      return None, errors

    args_dict, parse_errors = parse_args(args)
    errors += parse_errors

    cols_dict, parse_errors = parse_args(columns)
    errors += parse_errors

    code_data = dict(name=name, args=args_dict, columns=cols_dict, sql=sql)
    return ViewFunctionDocs(path, code_data, module, name, comment[:start_args],
                            comment[start_args:start_cols],
                            comment[start_cols:]), errors

  def check_comment(self) -> list[str]:
    errors = validate_desc(self)
    errors += validate_args(self)
    errors += validate_columns(self, code_data=True)
    return errors


# Check whether the name starts with module_name
def validate_name(name: str, module: str, upper: bool = False) -> list[str]:
  module_pattern = f'^{module}_.*'
  if upper:
    module_pattern = module_pattern.upper()
  starts_with_module_name = re.match(module_pattern, name)
  if module == 'common':
    if starts_with_module_name:
      return [(f"Invalid name in module {name}. "
               f"In module 'common' the name shouldn't "
               f"start with '{module_pattern}'.\n")]
  else:
    if not starts_with_module_name:
      return [(f"Invalid name in module {name}. "
               f"Name has to begin with '{module_pattern}'.\n")]
  return []


def validate_typed_comment(
    comment: str, comment_type: str,
    docs: Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"]
) -> list[str]:
  for line in comment:
    # Ignore only '--' line.
    if line == '--':
      continue

    m = re.match(typed_comment_pattern(), line)

    # Ignore untyped lines
    if not m:
      continue

    line_type = m.group(1)

    if line_type != comment_type:
      return [(
          f"Wrong comment type. Expected '{comment_type}', got '{line_type}'.\n"
          f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
  return []


def validate_desc(
    docs: Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"]
) -> list[str]:
  for line in docs.desc:
    if line == "--":
      continue
    return []
  return [(f"Missing documentation for {docs.name}\n"
           f"'{docs.name}' in {docs.path}:\n'{line}'\n")]


def validate_columns(docs: Union["TableViewDocs", "ViewFunctionDocs"],
                     code_data=False) -> list[str]:
  errors = validate_typed_comment(docs.columns, 'column', docs)

  if errors:
    return errors

  if code_data:
    code_cols = docs.code_data['columns']

  for line in docs.columns:
    # Ignore only '--' line.
    if line == '--' or not line.startswith('-- @column'):
      continue

    # Look for '-- @column' line as a column description
    m = re.match(column_pattern(), line)
    if not m:
      errors.append(f"Wrong column description.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    if not code_data:
      return errors

    col_name = m.group(1)
    if col_name not in code_cols:
      errors.append(f"There is no argument '{col_name}' specified in code.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    code_cols.pop(col_name)

  if not code_data:
    errors.append(f"Missing columns for {docs.name}\n{docs.path}\n")
    return errors

  if not code_cols:
    return errors

  errors.append(f"Missing documentation of columns: {list(code_cols.keys())}.\n"
                f"'{docs.name}' in {docs.path}:\n")
  return errors


def validate_args(docs: "FunctionDocs") -> list[str]:
  errors = validate_typed_comment(docs.args, 'arg', docs)

  if errors:
    return errors

  code_args = docs.code_data['args']
  for line in docs.args:
    # Ignore only '--' line.
    if line == '--' or not line.startswith('-- @'):
      continue

    m = re.match(args_pattern(), line)
    if m is None:
      errors.append("The arg docs formatting is wrong. It should be:\n"
                    "-- @arg [a-z_]* [A-Z]* {desc}\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      return errors

    arg_name, arg_type = m.group(1), m.group(2)
    if arg_name not in code_args:
      errors.append(f"There is not argument '{arg_name}' specified in code.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    code_arg_type = code_args.pop(arg_name)
    if arg_type != code_arg_type:
      errors.append(f"In the code, the type of '{arg_name}' is "
                    f"'{code_arg_type}', but according to the docs "
                    f"it is '{arg_type}'.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")

  if not code_args:
    return errors

  errors.append(f"Missing documentation of args: {list(code_args.keys())}.\n"
                f'{docs.path}\n')
  return errors


def validate_ret(docs: "FunctionDocs") -> list[str]:
  errors = validate_typed_comment(docs.ret, 'ret', docs)
  if errors:
    return errors

  code_ret_type = docs.code_data['ret']

  for line in docs.ret:
    # Ignore only '--' line.
    if line == '--' or not line.startswith('-- @ret'):
      continue

    m = re.match(function_return_pattern(), line)
    if m is None:
      return [("The return docs formatting is wrong. It should be:\n"
               "-- @ret [A-Z]* {desc}\n"
               f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
    docs_ret_type = m.group(1)
    if code_ret_type != docs_ret_type:
      return [(f"The return type in docs is '{docs_ret_type}', "
               f"but it is {code_ret_type} in code.\n"
               f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
    return []


def parse_args(args_str: str) -> tuple[dict, list[str]]:
  errors = []
  args = {}
  for arg_str in args_str.split(","):
    m = re.match(arg_pattern(), arg_str)
    if m is None:
      errors.append(f"Wrong arguments formatting for '{arg_str}'\n")
      continue
    args[m.group(1)] = m.group(2)
  return args, errors


def check_docs_for_object(path: str, module: str, sql: str, pattern: str,
                          docs_object: type):
  errors = []
  line_id_to_match = match_pattern(pattern, sql)
  lines = sql.split('\n')
  for line_id, matches in line_id_to_match.items():
    comment = fetch_comment(lines[line_id - 1::-1])
    docs, obj_errors = docs_object.create_from_comment(path, comment, module,
                                                       matches)
    errors += obj_errors
    if docs:
      errors += docs.check_comment()

  return errors


def check(path: str):
  errors = []

  # Get module name
  module_name = path.split('/stdlib/')[-1].split('/')[0]

  with open(path) as f:
    sql = f.read()

  errors += check_docs_for_object(path, module_name, sql,
                                  create_table_view_pattern(), TableViewDocs)
  errors += check_docs_for_object(path, module_name, sql,
                                  create_function_pattern(), FunctionDocs)
  errors += check_docs_for_object(path, module_name, sql,
                                  create_view_function_pattern(),
                                  ViewFunctionDocs)
  return errors


def main():
  errors = []
  metrics_sources = os.path.join(ROOT_DIR, 'src', 'trace_processor', 'stdlib')
  for root, _, files in os.walk(metrics_sources, topdown=True):
    for f in files:
      path = os.path.join(root, f)
      if path.endswith('.sql'):
        errors += check(path)
  sys.stderr.write("\n\n".join(errors))
  return 0 if len(errors) == 0 else 1


if __name__ == '__main__':
  sys.exit(main())
