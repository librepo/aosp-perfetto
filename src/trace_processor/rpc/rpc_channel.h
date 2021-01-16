/*
 * Copyright (C) 2021 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SRC_TRACE_PROCESSOR_RPC_RPC_CHANNEL_H_
#define SRC_TRACE_PROCESSOR_RPC_RPC_CHANNEL_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

namespace perfetto {
namespace trace_processor {

class TraceProcessor;

// This is used both by Wasm and HTTP module.
// Byte-stream oriented, deals with message tokenization.
class RpcChannel {
 public:
  // The size argument is a uint32_t and not size_t to avoid ABI mismatches
  // with Wasm (where size_t = uint32_t).
  using ReplyFunction = void (*)(const void* /*data*/, uint32_t /*len*/);
  explicit RpcChannel(ReplyFunction);
  // TODO Send vs Receive names.
  void Send(const void* data, size_t len);

 private:
  void OnMessage(const uint8_t* data, size_t len);

  ReplyFunction const reply_fn_;
  std::vector<uint8_t> rxbuf_;
  std::unique_ptr<TraceProcessor> tp_;
  int64_t tx_seq_id_ = 0;
  int64_t rx_seq_id_ = 0;
  int64_t total_bytes_parsed_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_RPC_RPC_CHANNEL_H_
