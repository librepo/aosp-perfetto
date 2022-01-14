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
from typing import BinaryIO, Dict, List, Optional, Tuple, Type, Union

from perfetto.trace_processor.resolver import *

TraceReference = Union[TraceResolver, TraceAddress, TraceContent]
TraceListReference = Union[TraceResolver, TraceAddress, List[TraceReference]]


class FileTraceResolver(TraceResolver):
  PREFIX: str = None

  def __init__(self, path: str):
    self.path = path

  def resolve_single(self) -> TraceResolver.Result:
    return TraceResolver.Result(
        trace=_file_generator(self.path), metadata=dict())

  @classmethod
  def from_args_str(cls: Type['FileTraceResolver'],
                    args_str: str) -> 'FileTraceResolver':
    return FileTraceResolver(args_str)


class ResolverRegistry:

  @dc.dataclass
  class Result:
    generator: TraceGenerator
    metadata: Dict[str, str]

  def __init__(self, resolvers: List[TraceResolver] = []):
    self.registry: Dict[str, Type[TraceResolver]] = dict()

    for resolver in resolvers:
      self.register(resolver)

  def register(self, provider: Type[TraceResolver]):
    self.registry[provider.PREFIX] = provider

  def resolve_single(self, ref: TraceReference) -> 'ResolverRegistry.Result':
    if isinstance(ref, TraceResolver):
      res = ref.resolve_single()
      return _merge_result(res, self.resolve_single(res.trace))

    if isinstance(ref, TraceAddress):
      res = self._resolve_address(ref)
      return _merge_result(res, self.resolve_single(res.trace))

    if hasattr(ref, 'read'):
      return ResolverRegistry.Result(_read_generator(ref), {})

    return ResolverRegistry.Result(ref, {})

  def resolve_list(self,
                   ref: TraceListReference) -> List['ResolverRegistry.Result']:
    if isinstance(ref, TraceResolver):
      return [
          _merge_result(res, self.resolve_single(res.trace))
          for res in ref.resolve_list()
      ]

    if isinstance(ref, TraceAddress):
      resolver = self._create_resolver_from_address(ref)
      return [
          _merge_result(res, self.resolve_single(res.trace))
          for res in resolver.resolve_list()
      ]

    return [self.resolve_single(r) for r in ref]

  def _create_resolver_from_address(self,
                                    address: TraceAddress) -> TraceResolver:
    resolver_name, arg = _parse_trace_address(address)
    resolver_cls = self.registry[resolver_name]
    return resolver_cls.from_args_str(arg)

  def _resolve_address(self, address: TraceAddress) -> TraceResolver.Result:
    res = self._create_resolver_from_address(address).resolve_single()
    if not isinstance(res.trace, TraceAddress):
      return res

    inner = self._resolve_address(res.trace)
    return TraceResolver.Result(
        inner, metadata=_merge_dicts(res.metadata, inner.metadata))


def _file_generator(path: str):
  with open(path, 'rb') as f:
    yield from _read_generator(f)


# Limit parsing file to 32MB to maintain parity with the UI
MAX_BYTES_LOADED = 32 * 1024 * 1024


def _read_generator(trace: BinaryIO):
  while True:
    chunk = trace.read(MAX_BYTES_LOADED)
    if not chunk:
      break
    yield chunk


def _merge_result(resolver_res: TraceResolver.Result,
                  registry_res: ResolverRegistry.Result
                 ) -> ResolverRegistry.Result:
  return ResolverRegistry.Result(
      generator=registry_res.generator,
      metadata=_merge_dicts(resolver_res.metadata, registry_res.metadata))


def _parse_trace_address(address: TraceAddress) -> Tuple[Optional[str], str]:
  # This is definitely a path and not a trace locator
  if address.startswith('/') or address.startswith('.'):
    return None, address

  # If there's no colon, it cannot be a locator
  idx = address.find(':')
  if idx == -1:
    return None, address

  return (address[:idx], address[idx + 1:])


def _merge_dicts(a: Dict[str, str], b: Dict[str, str]):
  return {**a, **b}
