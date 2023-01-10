/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_MANAGER_RPC_H_
#define SRC_TRACE_PROCESSOR_CLOUD_MANAGER_RPC_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <stddef.h>
#include <stdint.h>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"
#include "src/protozero/proto_ring_buffer.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class ManagerRpc {
 public:
  explicit ManagerRpc(std::unique_ptr<Manager>);
  ~ManagerRpc();

  // |RpcRequestFuture| takes a pointer to this.
  ManagerRpc(ManagerRpc&&) = delete;
  ManagerRpc& operator=(ManagerRpc&&) = delete;

  void Append(const void* data, size_t len);
  base::Stream<std::vector<uint8_t>> HandleOneRequest();

 private:
  class ResponseFuture : public base::Pollable<protozero::ConstBytes> {
   public:
    base::PollResult<protozero::ConstBytes> Poll(base::PollContext&) override;

   private:
    ManagerRpc* rpc_;
  };

  base::Stream<std::vector<uint8_t>> ParseOneRequest(const uint8_t* data,
                                                     size_t len);

  std::unique_ptr<Manager> manager_;
  protozero::ProtoRingBuffer rxbuf_;
  int64_t tx_seq_id_ = 0;
  int64_t rx_seq_id_ = 0;

  base::FlatHashMap<std::string, std::unique_ptr<ManagerSession>> sessions_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_MANAGER_RPC_H_
