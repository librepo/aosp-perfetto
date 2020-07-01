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

from urllib import request, parse
import json


class TraceProcessorHttp:

  def __init__(self, url):
    self.url = url

  def parse(self, chunk):
    str_data = str(json.dumps(chunk))
    byte_data = str_data.encode('utf-8')
    req = request.Request(self.url + '/parse', data=byte_data)
    return request.urlopen(req).read()

  def compute_metric(self, metrics):
    str_data = str(json.dumps(metrics))
    byte_data = str_data.encode('utf-8')
    req = request.Request(self.url + '/compute_metric', data=byte_data)
    return request.urlopen(req).read()

  def query(self, sql):
    str_data = str(json.dumps(sql))
    byte_data = str_data.encode('utf-8')
    req = request.Request(self.url + '/raw_query', data=byte_data)
    return request.urlopen(req).read()

  def notify_eof(self):
    return request.urlopen(self.url + '/notify_eof').read()

  def status(self):
    return request.urlopen(self.url + '/status').read()
