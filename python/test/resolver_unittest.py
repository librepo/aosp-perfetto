# Copyright (C) 2021 The Android Open Source Project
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

import unittest

from perfetto.trace_processor.resolver_impl import _parse_trace_address


class TestResolver(unittest.TestCase):

  def test_parse_trace_address(self):
    self.assertEqual(_parse_trace_address('/foo/bar'), (None, '/foo/bar'))
    self.assertEqual(_parse_trace_address('foo/bar'), (None, 'foo/bar'))
    self.assertEqual(_parse_trace_address('/foo/b:ar'), (None, '/foo/b:ar'))
    self.assertEqual(_parse_trace_address('./foo/b:ar'), (None, './foo/b:ar'))
    self.assertEqual(_parse_trace_address('foo/b:ar'), ('foo/b', 'ar'))
