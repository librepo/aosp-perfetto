#!/usr/bin/env python
# Copyright (C) 2020 The Android Open Source Project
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

import sys

pattern = 'import "third_party/perfetto/'


def main():
  [_, input_file, output_file] = sys.argv
  with open(input_file, 'r') as f:
    input_text = f.read()
  output_text = input_text.replace(pattern, 'import "')
  with open(output_file, 'w') as f:
    f.write(output_text)


if __name__ == "__main__":
  main()
