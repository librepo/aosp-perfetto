// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <string.h>
#include <random>
#include <vector>

#include <benchmark/benchmark.h>

#include "perfetto/ext/base/byte_vector.h"

namespace {

using perfetto::base::ByteVector;
using StdVector = std::vector<uint8_t>;

bool IsBenchmarkFunctionalOnly() {
  return getenv("BENCHMARK_FUNCTIONAL_TEST_ONLY") != nullptr;
}

void BenchmarkArgs(benchmark::internal::Benchmark* b) {
  if (IsBenchmarkFunctionalOnly()) {
    b->Arg(64);
  } else {
    b->RangeMultiplier(64)->Range(256, 1024 * 1024);
  }
}

PERFETTO_NO_INLINE void Consume(const uint8_t* data, size_t size) {
  uint8_t hash = 0;
  for (size_t i = 0; i < size; i++)
    hash += data[i];
  PERFETTO_CHECK(hash != 42 || size != 42);
}

inline void Append(StdVector* dst, const uint8_t* src, size_t size) {
  dst->insert(dst->end(), src, src + size);
}

inline void Append(ByteVector* dst, const uint8_t* src, size_t size) {
  dst->Append(src, size);
}

}  // namespace

template <typename VectorType>
static void BM_ByteVector_push_back(benchmark::State& state) {
  size_t len = static_cast<size_t>(state.range(0));
  for (auto _ : state) {
    VectorType vec;
    for (size_t i = 0; i < len; i++)
      vec.push_back(static_cast<uint8_t>(i));
    Consume(vec.data(), vec.size());
    benchmark::ClobberMemory();
  }
}

template <typename VectorType>
static void BM_ByteVector_resize_and_assign(benchmark::State& state) {
  std::minstd_rand0 rnd(0);
  size_t len = static_cast<size_t>(state.range(0));
  std::vector<uint8_t> rand_data;
  rand_data.resize(len);
  for (size_t i = 0; i < len; i++)
    rand_data[i] = static_cast<uint8_t>(rnd());

  for (auto _ : state) {
    VectorType vec;
    vec.resize(len);
    for (size_t i = 0; i < len; i++)
      vec[i] = rand_data[i];
    Consume(vec.data(), vec.size());
    benchmark::ClobberMemory();
  }
}

template <typename VectorType>
static void BM_ByteVector_protobuf_resize_and_shrink(benchmark::State& state) {
  std::minstd_rand0 rnd(0);
  size_t len = static_cast<size_t>(state.range(0));
  for (auto _ : state) {
    VectorType vec;
    while (vec.size() < len) {
      size_t old_size = vec.size();
      vec.resize(old_size + 20);
      uint8_t* wptr = &vec[old_size];
      for (size_t n = 0; n < 2 + (rnd() % 16); n++)
        *(wptr++) = static_cast<uint8_t>(rnd());
      vec.resize(static_cast<size_t>(wptr - vec.data()));
    }
    Consume(vec.data(), vec.size());
    benchmark::ClobberMemory();
  }
}

template <typename VectorType>
static void BM_ByteVector_protobuf_copy_from_stack(benchmark::State& state) {
  size_t len = static_cast<size_t>(state.range(0));
  std::minstd_rand0 rnd(0);
  for (auto _ : state) {
    VectorType vec;
    while (vec.size() < len) {
      uint8_t preamble[20];
      uint32_t preamble_size = 2 + (rnd() % 16);
      for (size_t n = 0; n < preamble_size; n++)
        preamble[n] = static_cast<uint8_t>(rnd());
      Append(&vec, preamble, preamble_size);
    }
    Consume(vec.data(), vec.size());
    benchmark::ClobberMemory();
  }
}

template <typename VectorType>
static void BM_ByteVector_append(benchmark::State& state) {
  size_t len = static_cast<size_t>(state.range(0));
  std::vector<uint8_t> src(len, static_cast<uint8_t>(0x42));

  for (auto _ : state) {
    VectorType vec;
    Append(&vec, src.data(), src.size());
    Consume(vec.data(), vec.size());
    benchmark::ClobberMemory();
  }
}

BENCHMARK_TEMPLATE(BM_ByteVector_push_back, ByteVector)->Apply(BenchmarkArgs);
BENCHMARK_TEMPLATE(BM_ByteVector_push_back, StdVector)->Apply(BenchmarkArgs);

BENCHMARK_TEMPLATE(BM_ByteVector_resize_and_assign, ByteVector)
    ->Apply(BenchmarkArgs);
BENCHMARK_TEMPLATE(BM_ByteVector_resize_and_assign, StdVector)
    ->Apply(BenchmarkArgs);

BENCHMARK_TEMPLATE(BM_ByteVector_append, ByteVector)->Apply(BenchmarkArgs);
BENCHMARK_TEMPLATE(BM_ByteVector_append, StdVector)->Apply(BenchmarkArgs);

BENCHMARK_TEMPLATE(BM_ByteVector_protobuf_resize_and_shrink, ByteVector)
    ->Apply(BenchmarkArgs);
BENCHMARK_TEMPLATE(BM_ByteVector_protobuf_resize_and_shrink, StdVector)
    ->Apply(BenchmarkArgs);

BENCHMARK_TEMPLATE(BM_ByteVector_protobuf_copy_from_stack, ByteVector)
    ->Apply(BenchmarkArgs);
BENCHMARK_TEMPLATE(BM_ByteVector_protobuf_copy_from_stack, StdVector)
    ->Apply(BenchmarkArgs);
