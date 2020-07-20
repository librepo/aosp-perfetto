#!/usr/bin/env python3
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

from urllib import request, error
import glob
import subprocess
import tempfile

SHELL_URL = 'http://get.perfetto.dev/trace_processor'


def load_shell():
  try:
    from .shell_vendor import load_tp_shell
    file = load_tp_shell()
  except ModuleNotFoundError:
    shell_path = glob.glob('**/trace_processor_shell', recursive=True)
    if not shell_path:
      file = tempfile.NamedTemporaryFile(delete=False)
      req = request.Request(SHELL_URL)
      with request.urlopen(req) as f:
        file.write(f.read())
      file.close()
    else:
      file = open(shell_path[0])

  subprocess.check_output(['chmod', '+x', file.name])
  subprocess.Popen([file.name, '-D'], stdout=subprocess.DEVNULL)

  while True:
    try:
      req = request.urlretrieve('http://localhost:9001/status')
      break
    except error.URLError:
      pass
  return 'localhost:9001'
