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

import dataclasses as dc
from typing import BinaryIO, Dict, Generator, List, Type, Union

TraceAddress = str
TraceGenerator = Generator[bytes, None, None]
TraceContent = Union[BinaryIO, TraceGenerator]


class TraceResolver:
  """"Resolves a trace address into a list of traces to load.

  This class can be subclassed to provide a pluggable mechanism for looking
  up traces using address strings.

  For example:
    class CustomTraceResolver(TraceResolver):
      PREFIX = 'custom'

      def __init__(self, devices: List[str] = None, id: str = None):
        self.devices = devices
        self.id = id
        self.db = init_db()

      def resolve_single(self):
        return TraceResolver.Result(
          trace=self.db.lookup_by_id(self.id)['path']
        )

      def resolve_list(self):
        traces = self.db.lookup_by_devices(self.devices)
        return [
          TraceResolver.Result(
            trace=t['path'],
            args={'iteration': t['iteration'], 'device': t['device']}
          )
          for t in traces
        ]

  Trace resolvers can be passed to trace processor directly:
    with TraceProcessor(CustomTraceResolver(id='abcdefg')) as tp:
      tp.query('select * from slice')

  Alternatively, a trace addesses can be passed:
    config = TraceProcessorConfig(
      resolver_registry=ResolverRegistry(resolvers=[CustomTraceResolver])
    )
    with TraceProcessor('custom:id=abcdefg', config=config) as tp:
      tp.query('select * from slice')
  """

  PREFIX: str = None

  @dc.dataclass
  class Result:
    # TraceAddress is present here because it allows recursive lookups (i.e.
    # a resolver which returns a path to a trace).
    trace: Union[TraceAddress, TraceContent]

    # metadata allows additional key-value pairs to be provided which are
    # associated for trace. For example, test names and iteration numbers
    # could be provivded for traces originating from lab tests.
    metadata: Dict[str, str]

    def __init__(self,
                 trace: Union[TraceAddress, TraceContent],
                 metadata: Dict[str, str] = dict()):
      self.trace = trace
      self.metadata = metadata

  def resolve_single(self) -> 'TraceResolver.Result':
    """Resolves a trace address into a single trace file.

    Subclasses should implement this method if they support producing a single
    trace from a trace address."""
    raise Exception("resolve_single is unimplemented for this resolver")

  def resolve_list(self) -> List['TraceResolver.Result']:
    """Resolves a trace address into a list of traces.

    Subclasses should implement this method if they support producing a list of
    trace from a trace address."""
    raise Exception("resolve_list is unimplemented for this resolver")

  @classmethod
  def from_args_str(cls: Type['TraceResolver'],
                    args_str: str) -> 'TraceResolver':
    """Creates a resolver from an args string.

    Args strings have the form:
    devices=list,of,values;id=some id here

    This is converted to a dictionary of the form:
    {'device'=['list', 'of', 'values'], 'id': 'some id here'}

    and passed as kwargs to the constructor of the trace resolver (see class
    documentation for info).

    Generally, sublcasses should not override this method as the standard
    trace address format should work for most usecases."""
    raise cls(**_args_str_to_dict(args_str))


def _args_str_to_dict(args_str: str) -> Dict[str, str]:
  """Converts an args string to a dictionary.

    Args strings have the form:
    devices=list,of,values;id=some id here

    This is converted to a dictionary of the form:
    {'device'=['list', 'of', 'values'], 'id': 'some id here'}
  """
  args_lst = args_str.split(';')
  args_dict = dict()
  for arg in args_lst:
    (key, value) = arg.split('=')
    lst = value.split(',')
    if len(lst) > 1:
      args_dict[key] = lst
    else:
      args_dict[key] = value
  return args_dict
