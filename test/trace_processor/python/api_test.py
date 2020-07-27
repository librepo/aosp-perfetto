from google.protobuf import descriptor_pb2
from google.protobuf import message_factory
from google.protobuf.descriptor_pool import DescriptorPool
import sys
import unittest

sys.path.append('../../../src/trace_processor/python/trace_processor')

from trace_processor.api import QueryResultIterator, Row
from src.trace_processor.python.trace_processor.loader import get_loader


class TestQueryResultIterator(unittest.TestCase):

  def __init__(self):
    # Load trace processor descriptor and add to descriptor pool
    dp = DescriptorPool()
    tp_descriptor_bytes = get_loader().read_tp_descriptor()
    tp_file_desc_set_pb2 = descriptor_pb2.FileDescriptorSet()
    tp_file_desc_set_pb2.MergeFromString(tp_descriptor_bytes)

    for f_desc_pb2 in tp_file_desc_set_pb2.file:
      self.dp.Add(f_desc_pb2)

    # Create cells batches to populate QueryResult
    batch_desc = dp.FindMessageTypeByName('perfetto.protos.CellsBatch')

    b1 = message_factory.MessageFactory().GetPrototype(batch_desc)
    b1.cells = [2, 2]
    b1.varint_cells = [100, 200]
    b1.is_last_batch = False
    self.batch_one = b1

    b2 = message_factory.MessageFactory().GetPrototype(batch_desc)
    b2.cells = [2, 2]
    b2.varint_cells = [300, 400]
    b2.is_last_batch = True
    self.batch_two = b2

  def test_onebatch(self):
    # Get result from api function
    qr_iterator = TestQueryResultIterator(['foo_id'], self.batch_two)

    # Construct expected results
    res_row = Row()
    values = [300, 400]

    for num, row in enumerate(qr_iterator):
      res_row.foo_id = values[num]
      assertIs(row, res_row)


if __name__ == '__main__':
  unittest.main()
