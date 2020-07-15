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

from .http import TraceProcessorHttp


class TraceProcessor:

  class QueryResultIterator:

    class Row:
      pass

    def __init__(self, column_names, batches):
      self.__cells = batches[0].cells
      self.__varint_cells = batches[0].varint_cells
      self.__float64_cells = batches[0].float64_cells
      self.__blob_cells = batches[0].blob_cells
      # TODO(aninditaghosh): Revisit string cells for larger traces
      self.__string_cells = batches[0].string_cells.split('\0')
      self.__column_names = column_names

    def get_cell_list(self, proto_index):
      if proto_index == 2:
        return self.__varint_cells
      elif proto_index == 3:
        return self.__float64_cells
      elif proto_index == 4:
        return self.__string_cells
      elif proto_index == 5:
        return self.__blob_cells
      else:
        return None

    def __iter__(self):
      self.__next_index = 0
      self.__row = self.Row()
      return self

    def __next__(self):
      if self.__next_index < len(self.__cells):
        for num, column_name in enumerate(self.__column_names):
          cell_list = self.get_cell_list(self.__cells[self.__next_index + num])
          if cell_list is not None:
            val = cell_list.pop(0)
          setattr(self.__row, column_name, val or None)
        self.__next_index = self.__next_index + len(self.__column_names)
        return self.__row
      else:
        raise StopIteration

  def __init__(self, uri):
    self.http = TraceProcessorHttp(uri)

  def query(self, sql):
    response = self.http.execute_query(sql)
    return self.QueryResultIterator(response.column_names, response.batch)

  def metric(self, metrics):
    response = self.http.compute_metric(metrics)
    if not response.error:
      return response.metrics
    else:
      raise Exception(response.error)
