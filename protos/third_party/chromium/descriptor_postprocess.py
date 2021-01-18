import argparse
import sys
from google.protobuf import descriptor_pb2


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument(
      'descriptor_path',
      type=str,
      help='Path to descriptor for post-processing')
  parser.add_argument(
      'out_path', type=str, help='Path to write filtered descriptor to')
  args = parser.parse_args()

  descriptor = descriptor_pb2.FileDescriptorSet()
  with open(args.descriptor_path, 'rb') as f:
    contents = f.read()
    descriptor.MergeFromString(contents)

  filtered_descriptor = descriptor_pb2.FileDescriptorSet()
  for file in descriptor.file:
    if file.name.startswith("protos/third_party/chromium"):
      new_file = filtered_descriptor.file.add()
      new_file.CopyFrom(file)

  with open(args.out_path, 'wb') as f:
    f.write(filtered_descriptor.SerializeToString())


if __name__ == "__main__":
  main()
