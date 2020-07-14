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

from trace_processor.http import TraceProcessorHttp


class TraceProcessor:

  class QueryResultIterator:

    def __init__(self, column_names, batch):
      self.__cells = batch[0].cells
      self.__varint_cells__ = batch[0].varint_cells
      self.__float64_cells__ = batch[0].float64_cells
      self.__blob_cells__ = batch[0].blob_cells
      self.__string_cells__ = batch[0].string_cells.split('\0')
      self.__column_names = column_names
      self.__cell_dict = {
          0: None,
          1: None,
          2: 'varint_cells',
          3: 'float64_cells',
          4: 'string_cells',
          5: 'blob_cells'
      }

    def __iter__(self):
      for num, column_name in enumerate(self.__column_names):
        cell_type = self.__cell_dict.get(self.__cells[num])
        if cell_type is not None:
          val = getattr(self, f'__{cell_type}__').pop(0)
        setattr(self, column_name, val or None)
      self.__next_cell_index = len(self.__column_names)
      return self

    def __next__(self):
      if self.__next_cell_index < len(self.__cells):
        for num, column_name in enumerate(self.__column_names):
          cell_type = self.__cell_dict.get(self.__cells[self.__next_cell_index +
                                                        num])
          if cell_type is not None:
            val = getattr(self, f'__{cell_type}__').pop(0)
          setattr(self, column_name, val or None)
        self.__next_cell_index = self.__next_cell_index + len(
            self.__column_names)
        return self
      else:
        raise StopIteration

  def __init__(self, uri):
    self.http = TraceProcessorHttp(uri)

  def query(self, sql):
    response = self.http.execute_query(sql)
    return self.QueryResultIterator(response.column_names, response.batch)


def main():
  tp = TraceProcessor('127.0.0.1:9001')
  res_it = tp.query('select * from slice limit 10')
  for row in res_it:
    print(row.name)


if __name__ == "__main__":
  main()
