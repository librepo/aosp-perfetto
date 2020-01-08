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
""" Writes a TypeScript index file that contains SHA256s of the passed files.

The output looks like this:
{
  "digest_all": "157848503f37ab56c1e93807e26d207162d2e38bce3e2369624234f1b8745108",
  "files": {
    "frontend_bundle.js": "0db1c12b01263aa670b26ede4fa27670f807f945be428fc53bbc4d6e4a2fd90d",
    "index.html": "34d44e3901800aba2269bf6ae71a034bc344dbbe80380551bbcbafb7a10a5263",
    ...
  }
}
"""

from __future__ import print_function

import argparse
import hashlib
import multiprocessing
import os
import sys


def hash_file(file_path):
  hasher = hashlib.sha256()
  with open(file_path, 'rb') as f:
    for chunk in iter(lambda: f.read(32768), b''):
      hasher.update(chunk)
    return file_path, hasher.hexdigest()


def hash_list(args):
  hasher = hashlib.sha256()
  for arg in args:
    hasher.update(arg)
  return hasher.hexdigest()


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--out', help='Path of the output file')
  parser.add_argument(
      '--strip', help='Strips the leading path in the generated file list')
  parser.add_argument('file_list', nargs=argparse.REMAINDER)
  args = parser.parse_args()

  # Compute the hash of each file (in parallel).
  pool = multiprocessing.Pool(multiprocessing.cpu_count() * 2)
  digests = dict(pool.map(hash_file, args.file_list))

  contents = '// __generated_by %s\n' % __file__
  contents += 'export const UI_DIST_MAP = {\n'
  contents += '  files: {\n'
  strip = args.strip + ('' if args.strip[-1] == os.path.sep else os.path.sep)
  for fname, digest in digests.iteritems():
    if not fname.startswith(strip):
      raise Exception('%s must start with %s (--strip arg)' % (fname, strip))
    fname = fname[len(strip):]
    contents += '    \'%s\': \'%s\',\n' % (fname, digest)
  contents += '  },\n'

  # Compute the hash of the all resources.
  contents += ' digest_all: \'%s\',\n' % hash_list(digests.values())
  contents += '};\n'

  with open(args.out + '.tmp', 'w') as fout:
    fout.write(contents)
  os.rename(args.out + '.tmp', args.out)


if __name__ == '__main__':
  sys.exit(main())
