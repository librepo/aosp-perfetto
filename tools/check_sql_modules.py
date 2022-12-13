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
import typing
import re
import sys
from sql_modules_utils import *

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class TableViewDocs:

  def __init__(self, columns: list, path: str):
    self.columns = columns
    self.path = path

  def create_from_comment(path: str, comment: list, module: str, matches):
    obj_type, name = matches[:2]
    if re.match(r'^internal_.*', name):
      return 0, None

    errors = validate_name(name, module)
    has_desc, has_cols = False, False
    col_start = 0
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == '--':
        continue

      # Break on SQL lines (lines with words without '--' at the beginning)
      # and empty lines.
      if not line or not line.startswith('--'):
        break

      if line.startswith('-- @column'):
        col_start = i
        continue

      if line.startswith('-- @'):
        sys.stderr.write(f"Wrong schema in {obj_type} '{name}'.\n")
        sys.stderr.write(f'{path}:\n"{line}"\n')
        return errors + 1, None

      if col_start == 0:
        has_desc = True

    if not has_desc:
      sys.stderr.write(f"No description in {obj_type} '{name}'.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      return errors + 1, None

    if col_start == 0:
      sys.stderr.write(f"No columns for {obj_type} '{name}'.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      return errors + 1, None

    return errors, TableViewDocs(comment[col_start:], path)

  def check_comment(self):
    errors = 0
    for line in self.columns:
      # Ignore only '--' line.
      if line == '--' or not line.startswith('-- @column'):
        continue

      # Look for '-- @column' line as a column description
      line = re.match(column_pattern(), line)
      if not line:
        sys.stderr.write(f"Wrong column description.\n")
        sys.stderr.write(f'{self.path}:\n"{line}"\n')
        errors += 1
        continue

      return errors

    sys.stderr.write((f"Missing columns for {obj_name}\n"))
    sys.stderr.write(f'{self.path}:\n"{line}"\n')
    return errors + 1


class FunctionDocs:

  def __init__(self, code_data: str, module: str, name: str, desc: str,
               args: list, ret_type: str, ret_name: str):
    self.code_data = code_data
    self.module = module
    self.name = name
    self.desc = desc
    self.args = args
    self.ret_type = ret_type
    self.ret_name = ret_name


# Check whether the name starts with module_name
def validate_name(name, module, upper=False):
  module_pattern = f'^{module}_.*'
  if upper:
    module_pattern = module_pattern.upper()
  starts_with_module_name = re.match(module_pattern, name)
  if module == 'common':
    if starts_with_module_name:
      sys.stderr.write(f"Invalid name in module {name}. "
                       f"In module 'common' the name shouldn't "
                       f"start with '{module_patern}'.\n")
      return 1
  else:
    if not starts_with_module_name:
      sys.stderr.write(f"Invalid name in module {name}. "
                       f"Name has to begin with '{module_pattern}'.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      return 1
  return 0


# Check that CREATE VIEW/TABLE has a matching schema before it.
def check_create_table_view(path, module, sql):
  line_id_to_match = match_pattern(create_table_view_pattern(), sql)
  lines = sql.split('\n')
  errors = 0
  for line_id, matches in line_id_to_match.items():
    comment = fetch_comment(lines[line_id - 1::-1])
    views_errors, x = TableViewDocs.create_from_comment(path, comment, module,
                                                        matches)
    errors += views_errors
    if x:
      errors += x.check_comment()

  return errors


def parse_args(args_str):
  errors = 0
  args = {}
  for arg_str in args_str.split(","):
    m = re.match(arg_pattern(), arg_str)
    if m is None:
      sys.stderr.write(f"Wrong arguments formatting for '{arg_str}'\n")
      errors += 1
      continue
    args[m.group(1)] = m.group(2)
  return errors, args


# Check that CREATE_FUNCTION has a matching schema before it.
def match_create_functions(sql):
  errors = 0

  line_to_match_dict = match_pattern(create_function_pattern(), sql)
  if not line_to_match_dict:
    return []

  functions = {}
  for line_id, match_groups in line_to_match_dict.items():
    name = match_groups[0]
    if re.match(r'^INTERNAL_.*', name):
      continue

    parse_errors, args = parse_args(match_groups[1])
    errors += parse_errors
    functions[line_id] = dict(
        name=name, args=args, ret_type=match_groups[2], sql=match_groups[3])

  return dict(sorted(functions.items()))


def check_function_docs(path, comment, fun_data):
  errors = 0
  has_ret, has_args, has_desc = False, False, False

  next_block = 0
  # Get documentation
  for i, line in enumerate(comment[next_block:]):
    # Ignore empty lines
    if line == "--":
      continue

    m = re.match('^-- @([a-z]*)', line)
    if m is None:
      has_desc = True
      continue

    line_type = m.group(1)
    if line_type == 'arg':
      next_block = i
      break

    if line_type == 'ret':
      sys.stderr.write(f"Return has to be after args.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      return errors

    sys.stderr.write(f"Comment type '{line_type}' is not a valid schema.\n")
    sys.stderr.write(f'{path}:\n"{line}"\n')
    errors += 1
    return errors

  # Get args
  for i, line in enumerate(comment[next_block:]):
    # Ignore empty lines
    if line == "--":
      continue

    m = re.match('^-- @([a-z]*)', line)
    if m is None:
      continue

    line_type = m.group(1)
    if line_type == 'ret':
      next_block = next_block + i
      break

    if line_type != 'arg':
      sys.stderr.write(f"Comment type '{line_type}' is not a valid schema.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      return errors

    m = re.match(args_pattern(), line)
    if m is None:
      sys.stderr.write("The arg docs formatting is wrong. It should be:\n"
                       "-- @arg [a-z_]* [A-Z]* {desc}\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    arg_name, arg_type = m.group(1), m.group(2)
    if arg_name not in fun_data['args']:
      sys.stderr.write(
          f"There is not argument '{arg_name}' specified in code.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    if arg_type != fun_data['args'][arg_name]:
      sys.stderr.write(
          f"In the code, the type of '{arg_name}' is "
          f"'{fun_data['args'][arg_name]}', but according to the docs "
          f"it is '{arg_type}'.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    has_args = True
    continue

  # Get return
  for i, line in enumerate(comment[next_block:]):
    if line == "--":
      continue

    m = re.match('^-- @([a-z]*)', line)
    if m is None:
      continue

    line_type = m.group(1)
    if line_type == 'arg':
      sys.stderr.write(f"Args can't be specified after ret.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      return errors

    if line_type != 'ret':
      sys.stderr.write(f"Comment type '{line_type}' is not a valid schema.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      return errors

    if has_ret:
      sys.stderr.write(f"Function can only return one element: '{line}'\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    m = re.match(function_return_pattern(), line)
    if m is None:
      sys.stderr.write("The return docs formatting is wrong. It should be:\n"
                       "-- @ret [A-Z]* {desc}\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    if fun_data['ret_type'] != m.group(1):
      sys.stderr.write(
          f"The code specifies {fun_data['ret_type']} as return type, "
          f"but its {m.group(1)} in docs.\n")
      sys.stderr.write(f'{path}:\n"{line}"\n')
      errors += 1
      continue

    has_ret = True
    continue

  if not has_ret:
    sys.stderr.write(f"Return value was not specified in the documentation "
                     f"of function '{fun_data['name']}'.\n")
    sys.stderr.write(f'{path}')
    errors += 1
    return errors

  if not has_args:
    sys.stderr.write(f"Arguments were not specified in the documentation "
                     f"of function '{fun_data['name']}'.\n")
    sys.stderr.write(f'{path}')
    errors += 1
    return errors

  if not has_desc:
    sys.stderr.write(f"Missing description of function '{fun_data['name']}'.\n")
    sys.stderr.write(f'{path}')
    errors += 1
    return errors

  return errors


def check_create_functions(path, module, sql):
  errors = 0
  matched_create_functions = match_create_functions(sql)

  if not bool(matched_create_functions):
    return errors

  lines = sql.split('\n')
  for line_id, fun_data in matched_create_functions.items():
    starts_with_module = fun_data['name'].startswith('{module}_'.upper())
    if module == 'common' and starts_with_module:
      sys.stderr.write(
          f"For module 'common', function name shouldn't start with "
          f"'COMMON_', as in {fun_data['name']}'.\n")
      sys.stderr.write(f'{path}')
      errors += 1
    if module != 'common' and not starts_with_module:
      sys.stderr.write(f"Function name ({fun_data['name']}) "
                       f"should start with '{module.upper()}_'\n")
      sys.stderr.write(f'{path}')
      errors += 1
    comment = fetch_comment(lines[line_id - 1::-1])
    errors += check_function_docs(path, comment, fun_data)

  return errors


def check(path):
  errors = 0

  # Get module name
  module_name = path.split('/stdlib/')[-1].split('/')[0]

  with open(path) as f:
    sql = f.read()

  errors += check_create_table_view(path, module_name, sql)
  errors += check_create_functions(path, module_name, sql)
  return errors


def main():
  errors = 0
  metrics_sources = os.path.join(ROOT_DIR, 'src', 'trace_processor', 'stdlib')
  for root, _, files in os.walk(metrics_sources, topdown=True):
    for f in files:
      path = os.path.join(root, f)
      if path.endswith('.sql'):
        errors += check(path)
  return 0 if errors == 0 else 1


if __name__ == '__main__':
  sys.exit(main())
