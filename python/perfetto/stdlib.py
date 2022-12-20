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

# This tool checks that every SQL object created without prefix
# 'internal_' is documented with proper schema.

from __future__ import absolute_import
from __future__ import division
from __future__ import print_function

import os
import re
import sys
from typing import Union, List, Tuple, Dict

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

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

from typing import List
import re
from enum import Enum

LOWER_NAME = r'[a-z_\d]*'
UPPER_NAME = r'[A-Z_\d]*'
ANY_WORDS = r'[A-Za-z_\d, \n]*'
TYPE = r'[A-Z]*'
SQL = r'[\s\S]*?'


class Pattern(Enum):
  CREATE_TABLE_VIEW = (
      # Match create table/view and catch type
      r'CREATE (?:VIRTUAL )?(TABLE|VIEW)?(?:IF NOT EXISTS)?\s*'
      # Catch the name
      fr'({LOWER_NAME})\s*(?:AS|USING)?.*')
  CREATE_FUNCTION = (
      r"SELECT\s*CREATE_FUNCTION\(\s*"
      # Function name: we are matching everything [A-Z]* between ' and ).
      fr"'\s*({UPPER_NAME})\s*\("
      # Args: anything before closing bracket with '.
      fr"({ANY_WORDS})\)',\s*"
      # Type: [A-Z]* between two '.
      fr"'({TYPE})',\s*"
      # Sql: Anything between ' and ');. We are catching \'.
      fr"'({SQL})'\s*\);")
  CREATE_VIEW_FUNCTION = (
      r"SELECT\s*CREATE_VIEW_FUNCTION\(\s*"
      # Function name: we are matching everything [A-Z]* between ' and ).
      fr"'({UPPER_NAME})\s*\("
      # Args: anything before closing bracket with '.
      fr"({ANY_WORDS})\)',\s*"
      # Return columns: anything between two '.
      fr"'\s*({ANY_WORDS})',\s*"
      # Sql: Anything between ' and ');. We are catching \'.
      fr"'({SQL})'\s*\);")
  COLUMN = fr'^-- @column\s*({LOWER_NAME})\s*(.*)'
  ARG_STR = fr"\s*({LOWER_NAME})\s*({TYPE})\s*"
  ARGS = fr'^-- @arg\s*({LOWER_NAME})\s*({TYPE})\s*(.*)'
  RETURN = fr"^-- @ret ({TYPE})\s*(.*)"
  TYPED_LINE = fr'^-- @([a-z]*)'


def fetch_comment(lines_reversed: List[str]) -> List[str]:
  comment_reversed = []
  for line in lines_reversed:
    # Break on empty line, as that suggests it is no longer a part of
    # this comment.
    if not line or not line.startswith('--'):
      break

    # The only  option left is a description, but it has to be after
    # schema columns.
    comment_reversed.append(line)

  comment_reversed.reverse()
  return comment_reversed


def match_pattern(pattern: Pattern, file_str: str) -> dict:
  objects = {}
  for match in re.finditer(pattern.value, file_str):
    line_id = file_str[:match.start()].count('\n')
    objects[line_id] = match.groups()
  return dict(sorted(objects.items()))


# Stores documentation for CREATE {TABLE|VIEW} with comment split into
# segments.
class TableViewDocs:

  def __init__(self, name: str, obj_type: str, desc: List[str],
               columns: List[str], path: str):
    self.name = name
    self.obj_type = obj_type
    self.desc = desc
    self.columns = columns
    self.path = path

  # Contructs new TableViewDocs from whole comment, by splitting it on typed
  # lines. Returns None for improperly structured schemas.
  @staticmethod
  def create_from_comment(path: str, comment: List[str], module: str,
                          matches: tuple) -> tuple["TableViewDocs", List[str]]:
    obj_type, name = matches[:2]

    # Ignore internal tables and views.
    if re.match(r"^internal_.*", name):
      return None, []

    errors = validate_name(name, module)
    col_start = None

    # Splits code into segments by finding beginning of column segment.
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == "--":
        continue

      m = re.match(Pattern.TYPED_LINE.value, line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == "column" and not col_start:
        col_start = i
        continue

    if not col_start:
      errors.append(f"No columns for {obj_type}.\n'{name}' in {path}'\n")
      return None, errors

    return (
        TableViewDocs(name, obj_type, comment[:col_start], comment[col_start:],
                      path),
        errors,
    )

  def check_comment(self) -> List[str]:
    errors = validate_desc(self)
    errors += validate_columns(self)
    return errors

  def parse_comment(self) -> dict:
    return {
        'name': self.name,
        'type': self.obj_type,
        'desc': parse_desc(self),
        'cols': parse_columns(self)
    }


# Stores documentation for CREATE_FUNCTION with comment split into segments.
class FunctionDocs:

  def __init__(
      self,
      path: str,
      data_from_sql: dict,
      module: str,
      name: str,
      desc: str,
      args: List[str],
      ret: List[str],
  ):
    self.path = path
    self.data_from_sql = data_from_sql
    self.module = module
    self.name = name
    self.desc = desc
    self.args = args
    self.ret = ret

  # Contructs new FunctionDocs from whole comment, by splitting it on typed
  # lines. Returns None for improperly structured schemas.
  @staticmethod
  def create_from_comment(path: str, comment: List[str], module: str,
                          matches: tuple) -> tuple["FunctionDocs", List[str]]:
    name, args, ret, sql = matches

    # Ignore internal functions.
    if re.match(r"^INTERNAL_.*", name):
      return None, []

    errors = validate_name(name, module, upper=True)
    start_args, start_ret = None, None

    # Splits code into segments by finding beginning of args and ret segments.
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == "--":
        continue

      m = re.match(Pattern.TYPED_LINE.value, line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == "arg" and not start_args:
        start_args = i
        continue

      if line_type == "ret" and not start_ret:
        start_ret = i
        continue

    if not start_ret or not start_args:
      errors.append(f"Function requires 'arg' and 'ret' comments.\n"
                    f"'{name}' in {path}")
      return None, errors

    args_dict, parse_errors = parse_args_str(args)
    data_from_sql = {'name': name, 'args': args_dict, 'ret': ret, 'sql': sql}
    return (
        FunctionDocs(
            path,
            data_from_sql,
            module,
            name,
            comment[:start_args],
            comment[start_args:start_ret],
            comment[start_ret:],
        ),
        errors + parse_errors,
    )

  def check_comment(self) -> List[str]:
    errors = validate_desc(self)
    errors += validate_args(self)
    errors += validate_ret(self)
    return errors

  def parse_comment(self) -> dict:
    ret_type, ret_desc = parse_ret(self)
    return {
        'name': self.name,
        'desc': parse_desc(self),
        'args': parse_args(self),
        'return_type': ret_type,
        'return_desc': ret_desc
    }


# Stores documentation for CREATE_VIEW_FUNCTION with comment split into
# segments.
class ViewFunctionDocs:

  def __init__(
      self,
      path: str,
      data_from_sql: str,
      module: str,
      name: str,
      desc: List[str],
      args: List[str],
      columns: List[str],
  ):
    self.path = path
    self.data_from_sql = data_from_sql
    self.module = module
    self.name = name
    self.desc = desc
    self.args = args
    self.columns = columns

  # Contructs new ViewFunctionDocs from whole comment, by splitting it on typed
  # lines. Returns None for improperly structured schemas.
  @staticmethod
  def create_from_comment(path: str, comment: List[str], module: str,
                          matches: tuple[str]
                         ) -> tuple["ViewFunctionDocs", List[str]]:
    name, args, columns, sql = matches

    # Ignore internal functions.
    if re.match(r"^INTERNAL_.*", name):
      return None, []

    errors = validate_name(name, module, upper=True)
    start_args, start_cols = None, None

    # Splits code into segments by finding beginning of args and cols segments.
    for i, line in enumerate(comment):
      # Ignore only '--' line.
      if line == "--":
        continue

      m = re.match(Pattern.TYPED_LINE.value, line)

      # Ignore untyped lines
      if not m:
        continue

      line_type = m.group(1)
      if line_type == "arg" and not start_args:
        start_args = i
        continue

      if line_type == "column" and not start_cols:
        start_cols = i
        continue

    if not start_cols or not start_args:
      errors.append(f"Function requires 'arg' and 'column' comments.\n"
                    f"'{name}' in {path}")
      return None, errors

    args_dict, parse_errors = parse_args_str(args)
    errors += parse_errors

    cols_dict, parse_errors = parse_args_str(columns)
    errors += parse_errors

    data_from_sql = dict(name=name, args=args_dict, columns=cols_dict, sql=sql)
    return (
        ViewFunctionDocs(
            path,
            data_from_sql,
            module,
            name,
            comment[:start_args],
            comment[start_args:start_cols],
            comment[start_cols:],
        ),
        errors,
    )

  def check_comment(self) -> List[str]:
    errors = validate_desc(self)
    errors += validate_args(self)
    errors += validate_columns(self, use_data_from_sql=True)
    return errors

  def parse_comment(self) -> dict:
    return {
        'name': self.name,
        'desc': parse_desc(self),
        'args': parse_args(self),
        'cols': parse_columns(self)
    }


# Whether the name starts with module_name.
def validate_name(name: str, module: str, upper: bool = False) -> List[str]:
  module_pattern = f"^{module}_.*"
  if upper:
    module_pattern = module_pattern.upper()
  starts_with_module_name = re.match(module_pattern, name)
  if module == "common":
    if starts_with_module_name:
      return [(f"Invalid name in module {name}. "
               f"In module 'common' the name shouldn't "
               f"start with '{module_pattern}'.\n")]
  else:
    if not starts_with_module_name:
      return [(f"Invalid name in module {name}. "
               f"Name has to begin with '{module_pattern}'.\n")]
  return []


# Whether the only typed comment in provided comment segment is of type
# `comment_type`.
def validate_typed_comment(
    comment_segment: str,
    comment_type: str,
    docs: Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"],
) -> List[str]:
  for line in comment_segment:
    # Ignore only '--' line.
    if line == "--":
      continue

    m = re.match(Pattern.TYPED_LINE.value, line)

    # Ignore untyped lines
    if not m:
      continue

    line_type = m.group(1)

    if line_type != comment_type:
      return [(
          f"Wrong comment type. Expected '{comment_type}', got '{line_type}'.\n"
          f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
  return []


# Whether comment segment with description of the object contains content.
def validate_desc(
    docs: Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"]
) -> List[str]:
  for line in docs.desc:
    if line == "--":
      continue
    return []
  return [(f"Missing documentation for {docs.name}\n"
           f"'{docs.name}' in {docs.path}:\n'{line}'\n")]


# Whether comment segment about columns contain proper schema. Can be matched
# against parsed SQL data by setting `use_data_from_sql`.
def validate_columns(docs: Union["TableViewDocs", "ViewFunctionDocs"],
                     use_data_from_sql=False) -> List[str]:
  errors = validate_typed_comment(docs.columns, "column", docs)

  if errors:
    return errors

  if use_data_from_sql:
    cols_from_sql = docs.data_from_sql["columns"]

  for line in docs.columns:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @column"):
      continue

    # Look for '-- @column' line as a column description
    m = re.match(Pattern.COLUMN.value, line)
    if not m:
      errors.append(f"Wrong column description.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    if not use_data_from_sql:
      return errors

    col_name = m.group(1)
    if col_name not in cols_from_sql:
      errors.append(f"There is no argument '{col_name}' specified in code.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    cols_from_sql.pop(col_name)

  if not use_data_from_sql:
    errors.append(f"Missing columns for {docs.name}\n{docs.path}\n")
    return errors

  if not cols_from_sql:
    return errors

  errors.append(
      f"Missing documentation of columns: {list(cols_from_sql.keys())}.\n"
      f"'{docs.name}' in {docs.path}:\n")
  return errors


# Whether comment segment about columns contain proper schema. Matches against
# parsed SQL data.
def validate_args(docs: "FunctionDocs") -> List[str]:
  errors = validate_typed_comment(docs.args, "arg", docs)

  if errors:
    return errors

  args_from_sql = docs.data_from_sql["args"]
  for line in docs.args:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @"):
      continue

    m = re.match(Pattern.ARGS.value, line)
    if m is None:
      errors.append("The arg docs formatting is wrong. It should be:\n"
                    "-- @arg [a-z_]* [A-Z]* {desc}\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      return errors

    arg_name, arg_type = m.group(1), m.group(2)
    if arg_name not in args_from_sql:
      errors.append(f"There is not argument '{arg_name}' specified in code.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")
      continue

    arg_type_from_sql = args_from_sql.pop(arg_name)
    if arg_type != arg_type_from_sql:
      errors.append(f"In the code, the type of '{arg_name}' is "
                    f"'{arg_type_from_sql}', but according to the docs "
                    f"it is '{arg_type}'.\n"
                    f"'{docs.name}' in {docs.path}:\n'{line}'\n")

  if not args_from_sql:
    return errors

  errors.append(
      f"Missing documentation of args: {list(args_from_sql.keys())}.\n"
      f"{docs.path}\n")
  return errors


# Whether comment segment about return contain proper schema. Matches against
# parsed SQL data.
def validate_ret(docs: "FunctionDocs") -> List[str]:
  errors = validate_typed_comment(docs.ret, "ret", docs)
  if errors:
    return errors

  ret_type_from_sql = docs.data_from_sql["ret"]

  for line in docs.ret:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @ret"):
      continue

    m = re.match(Pattern.RETURN.value, line)
    if m is None:
      return [("The return docs formatting is wrong. It should be:\n"
               "-- @ret [A-Z]* {desc}\n"
               f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
    docs_ret_type = m.group(1)
    if ret_type_from_sql != docs_ret_type:
      return [(f"The return type in docs is '{docs_ret_type}', "
               f"but it is {ret_type_from_sql} in code.\n"
               f"'{docs.name}' in {docs.path}:\n'{line}'\n")]
    return []


# Parses string with multiple arguments with type separated by comma into dict.
def parse_args_str(args_str: str) -> tuple[dict, List[str]]:
  errors = []
  args = {}
  for arg_str in args_str.split(","):
    m = re.match(Pattern.ARG_STR.value, arg_str)
    if m is None:
      errors.append(f"Wrong arguments formatting for '{arg_str}'\n")
      continue
    args[m.group(1)] = m.group(2)
  return args, errors


def get_text(line: str, no_break_line: bool = True) -> str:
  line = line.lstrip('--').strip()
  if not line:
    return '' if no_break_line else '\n'
  return line


def parse_desc(docs: Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"]
              ) -> str:
  desc_lines = [get_text(line, False) for line in docs.desc]
  return ' '.join(desc_lines).strip('\n').strip()


# Whether comment segment about columns contain proper schema. Can be matched
# against parsed SQL data by setting `use_data_from_sql`.
def parse_columns(docs: Union["TableViewDocs", "ViewFunctionDocs"]) -> dict:
  cols = {}
  last_col = None
  last_desc = []
  for line in docs.columns:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @column"):
      last_desc.append(get_text(line))
      continue

    # Look for '-- @column' line as a column description
    m = re.match(Pattern.COLUMN.value, line)
    if last_col:
      cols[last_col] = ' '.join(last_desc)
    last_col, last_desc = m.group(1), [m.group(2)]

  cols[last_col] = ' '.join(last_desc)
  return cols


def parse_args(docs: "FunctionDocs") -> dict:
  args = {}
  last_arg, last_desc, last_type = None, [], None
  for line in docs.args:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @arg"):
      last_desc.append(get_text(line))
      continue

    m = re.match(Pattern.ARGS.value, line)
    if last_arg:
      args[last_arg] = {'type': last_type, 'desc': ' '.join(last_desc)}
    last_arg, last_type, last_desc = m.group(1), m.group(2), [m.group(3)]

  args[last_arg] = {'type': last_type, 'desc': ' '.join(last_desc)}
  return args


# Whether comment segment about return contain proper schema. Matches against
# parsed SQL data.
def parse_ret(docs: "FunctionDocs") -> tuple:
  desc = []
  for line in docs.ret:
    # Ignore only '--' line.
    if line == "--" or not line.startswith("-- @ret"):
      desc.append(get_text(line))

    m = re.match(Pattern.RETURN.value, line)
    ret_type, desc = m.group(1), [m.group(2)]
  return (ret_type, ' '.join(desc))


# After matching file to pattern, fetches and validates related documentation.
def parse_typed_docs(
    path: str, module: str, sql: str, pattern: Pattern,
    docs_object: type) -> Tuple[List[
        Union["TableViewDocs", "FunctionDocs", "ViewFunctionDocs"]], List[str]]:
  errors = []
  line_id_to_match = match_pattern(pattern, sql)
  lines = sql.split("\n")
  all_typed_docs = []
  for line_id, matches in line_id_to_match.items():
    # Fetch comment by looking at lines over beginning of match in reverse
    # order.
    comment = fetch_comment(lines[line_id - 1::-1])
    typed_docs, obj_errors = docs_object.create_from_comment(
        path, comment, module, matches)
    errors += obj_errors

    if not typed_docs:
      continue

    errors += typed_docs.check_comment()

    if not errors:
      all_typed_docs.append(typed_docs)

  return all_typed_docs, errors


def check(path: str) -> List[str]:
  errors = []

  # Get module name
  module_name = path.split("/stdlib/")[-1].split("/")[0]

  with open(path) as f:
    sql = f.read()

  errors += parse_typed_docs(path, module_name, sql, Pattern.CREATE_TABLE_VIEW,
                             TableViewDocs)[1]
  errors += parse_typed_docs(path, module_name, sql, Pattern.CREATE_FUNCTION,
                             FunctionDocs)[1]
  errors += parse_typed_docs(path, module_name, sql,
                             Pattern.CREATE_VIEW_FUNCTION, ViewFunctionDocs)[1]
  return errors


def parse_file_to_dict(path: str, sql: str) -> Tuple[Dict[str, any], List[str]]:

  # Get module name
  module_name = path.split("/stdlib/")[-1].split("/")[0]

  imports, import_errors = parse_typed_docs(path, module_name, sql,
                                            Pattern.CREATE_TABLE_VIEW,
                                            TableViewDocs)
  functions, function_errors = parse_typed_docs(path, module_name, sql,
                                                Pattern.CREATE_FUNCTION,
                                                FunctionDocs)
  view_functions, view_function_errors = parse_typed_docs(
      path, module_name, sql, Pattern.CREATE_VIEW_FUNCTION, ViewFunctionDocs)

  errors = import_errors + function_errors + view_function_errors

  if errors:
    sys.stderr.write("\n\n".join(errors))

  return ({
      'imports': [imp.parse_comment() for imp in imports if imp],
      'functions': [fun.parse_comment() for fun in functions if fun],
      'view_functions': [
          view_fun.parse_comment() for view_fun in view_functions if view_fun
      ]
  }, errors)
