from google.protobuf import descriptor_pb2
from google.protobuf import message_factory
from google.protobuf.descriptor_pool import DescriptorPool
import os
import sys
import unittest

sys.path.append(os.path.abspath('src/trace_processor/python/trace_processor/*'))

from api import TraceProcessor
import protos


class TestQueryResultIterator(unittest.TestCase):

  def test_onebatchint(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    values = [100, 200]

    # Create cells batch to populate QueryResult
    batch = protos.ProtoFactory().CellsBatch()
    batch.cells.extend([2, 2])
    batch.varint_cells.extend(values)
    batch.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id'], [batch])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = values[num]
      self.assertIsInstance(res_row.foo_id, int)
      self.assertIsInstance(row.foo_id, int)
      self.assertEqual(row.foo_id, res_row.foo_id)

  def test_manybatchesint(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    values = [100, 200, 300, 400]

    # Create cells batches to populate QueryResult
    batch_1 = protos.ProtoFactory().CellsBatch()
    batch_1.cells.extend([2, 2])
    batch_1.varint_cells.extend([100, 200])
    batch_1.is_last_batch = False

    batch_2 = protos.ProtoFactory().CellsBatch()
    batch_2.cells.extend([2, 2])
    batch_2.varint_cells.extend([300, 400])
    batch_2.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id'],
                                                         [batch_1, batch_2])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = values[num]
      self.assertIsInstance(res_row.foo_id, int)
      self.assertIsInstance(row.foo_id, int)
      self.assertEqual(row.foo_id, res_row.foo_id)

  def test_onebatchstring(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    values = ['foo1', 'bar1']

    # Create cells batch to populate QueryResult
    batch = protos.ProtoFactory().CellsBatch()
    batch.cells.extend([4, 4])
    batch.string_cells = "\0".join(values)
    batch.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id'], [batch])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = values[num]
      self.assertIsInstance(res_row.foo_id, str)
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, res_row.foo_id)

  def test_manybatchesstring(self):
    # Construct expected results
    res_row = api.TraceProcessor.Row()
    values = ['foo1', 'bar1', 'foo2', 'bar2']

    # Create cells batch to populate QueryResult
    batch_1 = protos.ProtoFactory().CellsBatch()
    batch_1.cells.extend([4, 4])
    batch_1.string_cells = "\0".join(values[:2])
    batch_1.is_last_batch = False

    batch_2 = protos.ProtoFactory().CellsBatch()
    batch_2.cells.extend([4, 4])
    batch_2.string_cells = "\0".join(values[2:])
    batch_2.is_last_batch = True

    # Get result from api function
    qr_iterator = api.TraceProcessor.QueryResultIterator(['foo_id'],
                                                         [batch_1, batch_2])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      res_row.foo_id = values[num]
      self.assertIsInstance(res_row.foo_id, str)
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, res_row.foo_id)


if __name__ == '__main__':
  unittest.main()
