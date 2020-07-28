import argparse
import os
import sys
import unittest

sys.path.append(os.path.abspath('src/trace_processor/python'))
from trace_processor.api import TraceProcessor
from trace_processor.protos import ProtoFactory

sys.path.append(os.path.abspath('test/data/example_android_trace_30s.pb'))


class TestQueryResultIterator(unittest.TestCase):

  def test_onebatch(self):
    # Construct expected results
    int_values = [100, 200]
    str_values = ['bar1', 'bar2']

    # Create cells batch to populate QueryResult
    batch = ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch.cells.extend([4, 2, 4, 2])
    batch.varint_cells.extend(int_values)
    batch.string_cells = "\0".join(str_values)
    batch.is_last_batch = True

    # Get result from api function
    qr_iterator = TraceProcessor.QueryResultIterator(['foo_id', 'foo_num'],
                                                     [batch])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, str_values[num])
      self.assertIsInstance(row.foo_num, int)
      self.assertEqual(row.foo_num, int_values[num])

  def test_manybatches(self):
    # Construct expected results
    int_values = [100, 200, 300, 400]
    str_values = ['bar1', 'bar2', 'bar3', 'bar4']

    # Create cells batches to populate QueryResult
    batch_1 = ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch_1.cells.extend([4, 2, 4, 2])
    batch_1.varint_cells.extend(int_values[:2])
    batch_1.string_cells = "\0".join(str_values[:2])
    batch_1.is_last_batch = False

    batch_2 = ProtoFactory().CellsBatch()
    # The numbers input into cells correspond the the CellType enum values
    # defined under trace_processor.proto
    batch_2.cells.extend([4, 2, 4, 2])
    batch_2.varint_cells.extend(int_values[2:])
    batch_2.string_cells = "\0".join(str_values[2:])
    batch_2.is_last_batch = True

    # Get result from api function
    qr_iterator = TraceProcessor.QueryResultIterator(['foo_id', 'foo_num'],
                                                     [batch_1, batch_2])

    # Assert results are as expected
    for num, row in enumerate(qr_iterator):
      self.assertIsInstance(row.foo_id, str)
      self.assertEqual(row.foo_id, str_values[num])
      self.assertIsInstance(row.foo_num, int)
      self.assertEqual(row.foo_num, int_values[num])


class TestApi(unittest.TestCase):

  def test_tracefile(self):
    # Pass in path to trace_processor_shell as an input argument
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--shell", help="Absolute path to a trace processor binary", type=str)
    args = parser.parse_args()
    # Get path to binary from args and construct TraceProcessor
    tp = TraceProcessor(
        file_path=os.path.abspath('test/data/example_android_trace_30s.pb'),
        bin_path=args.shell)

    # Test if query returns desires results
    dur_result = [
        178646, 119740, 58073, 155000, 173177, 20209377, 3589167, 90104, 275312,
        65313
    ]
    qr_iterator = tp.query('select * from slice limit 10')

    for num, row in enumerate(qr_iterator):
      self.assertIsInstance(row.type, str)
      self.assertEqual(row.type, 'internal_slice')
      self.assertIsInstance(row.dur, int)
      self.assertEqual(row.dur, dur_result[num])

    tp.close()


if __name__ == '__main__':
  unittest.main()
