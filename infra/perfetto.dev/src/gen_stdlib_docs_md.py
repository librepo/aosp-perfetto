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
# disibuted under the License is disibuted on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

from __future__ import absolute_import
from __future__ import division
from __future__ import print_function

import argparse
import os
import re
import sys
import json

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--input', required=True)
  parser.add_argument('--output', required=True)
  args = parser.parse_args()

  with open(args.input, 'r') as f:
    modules = json.load(f)

  summary_objs = []
  s = []
  for module_name, module_files in modules.items():
    s.append(f'## {module_name}')
    for file_dict in module_files:
      s.append(f'### {file_dict["import_key"]}')
      if file_dict['imports']:
        s.append(f'#### Views/Tables')
        for import_dict in file_dict['imports']:
          summary_objs.append(f'{import_dict["name"]}|'
                              f'{file_dict["import_key"]}|'
                              f'{import_dict["desc"].split(". ")[0]}')
          s.append(f'**{import_dict["name"]}**, {import_dict["type"]}\n')
          s.append(f'{import_dict["desc"]}')
          s.append(f'Column | Description')
          s.append(f'------ | -----------')
          for name, desc in import_dict['cols'].items():
            s.append(f'{name} | {desc}')

  with open(args.output, 'w+') as f:
    f.write("# SQL standard library\n")
    f.write("## Views/Tables summary\n")
    f.write('Name | Import | Description\n')
    f.write('---- | ------ | -----------\n')
    f.write('\n'.join(summary_objs))
    f.write('\n\n')
    f.write('\n'.join(s))

  return 0


if __name__ == '__main__':
  sys.exit(main())
