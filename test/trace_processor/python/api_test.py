from google.protobuf import descriptor_pb2
from google.protobuf import message_factory
from google.protobuf.descriptor_pool import DescriptorPool
import os
import sys
import unittest

sys.path.append(os.path.abspath('src/trace_processor/python/trace_processor'))

from api import QueryResultIterator
import protos


class TestQueryResultIterator(unittest.TestCase):

  def test_onebatch(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    int_values = [100, 200]
    str_values = ['bar1', 'bar2']

    # Create cells batch to populate QueryResult
    batch = protos.ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch.cells.extend([4, 2, 4, 2])
    batch.varint_cells.extend(int_values)
    batch.string_cells = "\0".join(str_values)
    batch.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id', 'foo_num'],
                                                         [batch])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = str_values[num]
      res_row.foo_num = int_values[num]
      self.assertIsInstance(res_row.foo_id, str)
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, res_row.foo_id)
      self.assertIsInstance(res_row.foo_num, int)
      self.assertIsInstance(row.foo_num, ont)
      self.assertEqual(row.foo_num, res_row.foo_num)

  def test_manybatches(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    int_values = [100, 200, 300, 400]
    str_values = ['bar1', 'bar2', 'bar3', 'bar4']

    # Create cells batches to populate QueryResult
    batch_1 = protos.ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch_1.cells.extend([4, 2, 4, 2])
    batch_1.varint_cells.extend(int_values[:2])
    batch_1.string_cells = "\0".join(str_values[:2])
    batch_1.is_last_batch = False

    batch_2 = protos.ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch_2.cells.extend([4, 2, 4, 2])
    batch_2.varint_cells.extend(int_values[2:])
    batch_2.string_cells = "\0".join(str_values[2:])
    batch_2.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id', 'foo_num'],
                                                         [batch_1, batch_2])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = str_values[num]
      res_row.foo_num = int_values[num]
      self.assertIsInstance(res_row.foo_id, str)
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, res_row.foo_id)
      self.assertIsInstance(res_row.foo_num, int)
      self.assertIsInstance(row.foo_num, ont)
      self.assertEqual(row.foo_num, res_row.foo_num)


if __name__ == '__main__':
  unittest.main()
