/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

#include <grpcpp/client_context.h>
#include <grpcpp/support/status.h>
#include "perfetto/base/logging.h"
#include "protos/perfetto/bigtrace/orchestrator.pb.h"
#include "src/bigtrace/orchestrator/orchestrator_impl.h"

namespace perfetto::bigtrace {
namespace {
const uint32_t kBufferPushDelay = 100;

grpc::Status ExecuteQueryOnTrace(
    std::string sql_query,
    std::string trace,
    grpc::Status query_status,
    std::mutex& status_lock,
    std::mutex& buffer_lock,
    std::vector<protos::BigtraceQueryResponse>& response_buffer,
    std::unique_ptr<protos::BigtraceWorker::Stub>& stub,
    ContextThread* context_thread) {
  protos::BigtraceQueryTraceArgs trace_args;
  protos::BigtraceQueryTraceResponse trace_response;

  trace_args.set_sql_query(sql_query);
  trace_args.set_trace(trace);
  grpc::Status status = stub->QueryTrace(context_thread->client_context.get(),
                                         trace_args, &trace_response);
  if (!status.ok()) {
    PERFETTO_ELOG("QueryTrace returned an error status %s",
                  status.error_message().c_str());
    {
      std::lock_guard<std::mutex> status_guard(status_lock);
      query_status = status;
    }
  } else {
    protos::BigtraceQueryResponse response;
    response.set_trace(trace_response.trace());
    for (const protos::QueryResult& query_result : trace_response.result()) {
      response.add_result()->CopyFrom(query_result);
    }
    std::lock_guard<std::mutex> buffer_guard(buffer_lock);
    response_buffer.emplace_back(std::move(response));
  }
  return status;
}

void ThreadRunLoop(ContextThread* context_thread,
                   TraceAddressPool& address_pool,
                   std::string sql_query,
                   grpc::Status query_status,
                   std::mutex& status_lock,
                   std::mutex& buffer_lock,
                   std::vector<protos::BigtraceQueryResponse>& response_buffer,
                   std::unique_ptr<protos::BigtraceWorker::Stub>& stub) {
  for (;;) {
    auto maybe_trace_address = address_pool.Pop();
    if (!maybe_trace_address) {
      return;
    }

    context_thread->client_context = std::make_unique<grpc::ClientContext>();

    if (context_thread->is_thread_cancelled) {
      address_pool.MarkCancelled(std::move(*maybe_trace_address));
      return;
    }

    grpc::Status status = ExecuteQueryOnTrace(
        sql_query, *maybe_trace_address, query_status, status_lock, buffer_lock,
        response_buffer, stub, context_thread);

    if (!status.ok()) {
      if (status.error_code() == grpc::StatusCode::CANCELLED) {
        address_pool.MarkCancelled(std::move(*maybe_trace_address));
      }
      return;
    }
  }
}

}  // namespace

OrchestratorImpl::OrchestratorImpl(
    std::unique_ptr<protos::BigtraceWorker::Stub> stub,
    uint32_t max_query_concurrency)
    : stub_(std::move(stub)), max_query_concurrency_(max_query_concurrency) {}

grpc::Status OrchestratorImpl::Query(
    grpc::ServerContext*,
    const protos::BigtraceQueryArgs* args,
    grpc::ServerWriter<protos::BigtraceQueryResponse>* writer) {
  grpc::Status query_status;
  std::mutex status_lock;
  std::mutex buffer_lock;
  const std::string& sql_query = args->sql_query();
  const std::vector<std::string> traces(args->traces().begin(),
                                        args->traces().end());

  std::vector<protos::BigtraceQueryResponse> response_buffer;
  uint64_t trace_count = static_cast<uint64_t>(args->traces_size());

  TraceAddressPool address_pool(traces);

  query_count_++;

  ResizableTaskPool task_pool([&](ContextThread* new_context_thread) {
    ThreadRunLoop(new_context_thread, address_pool, sql_query, query_status,
                  status_lock, buffer_lock, response_buffer, stub_);
  });

  uint64_t pushed_response_count = 0;
  uint32_t last_query_count = 0;

  for (;;) {
    uint32_t current_query_count = query_count_;
    {
      if (current_query_count == 0) {
        break;
      }

      // Resize on query count change
      if (last_query_count != current_query_count) {
        auto new_size =
            std::min(std::max<uint32_t>(address_pool.RemainingCount(), 1u),
                     max_query_concurrency_ / current_query_count);
        task_pool.Resize(new_size);
        last_query_count = current_query_count;
      }
    }

    // Break if error or complete
    {
      std::lock_guard<std::mutex> status_guard(status_lock);
      if (pushed_response_count == trace_count || !query_status.ok()) {
        break;
      }
    }

    // Wait
    std::this_thread::sleep_for(std::chrono::milliseconds(kBufferPushDelay));
    if (response_buffer.empty()) {
      continue;
    }

    // Push to buffer
    std::vector<protos::BigtraceQueryResponse> buffer;
    {
      std::lock_guard<std::mutex> buffer_guard(buffer_lock);
      buffer = std::move(response_buffer);
      response_buffer.clear();
    }
    for (protos::BigtraceQueryResponse& response : buffer) {
      writer->Write(std::move(response));
    }
    pushed_response_count += buffer.size();
  }

  task_pool.JoinAll();

  query_count_--;

  return query_status;
}

TraceAddressPool::TraceAddressPool(
    const std::vector<std::string>& trace_addresses)
    : trace_addresses_(trace_addresses) {}

std::optional<std::string> TraceAddressPool::Pop() {
  std::lock_guard<std::mutex> trace_addresses_guard(trace_addresses_lock_);
  if (trace_addresses_.size() == 0) {
    return std::nullopt;
  }
  std::string trace_address = trace_addresses_.back();
  trace_addresses_.pop_back();
  return trace_address;
}

void TraceAddressPool::MarkCancelled(std::string trace_address) {
  std::lock_guard<std::mutex> guard(trace_addresses_lock_);
  running_queries_--;
  trace_addresses_.push_back(std::move(trace_address));
}

uint32_t TraceAddressPool::RemainingCount() {
  std::lock_guard<std::mutex> guard(trace_addresses_lock_);
  return static_cast<uint32_t>(trace_addresses_.size()) + running_queries_;
}

ResizableTaskPool::ResizableTaskPool(std::function<void(ContextThread*)> fn)
    : fn_(std::move(fn)) {}

void ResizableTaskPool::Resize(uint32_t new_size) {
  if (size_t old_size = context_threads_.size(); new_size < old_size) {
    for (size_t i = new_size; i < old_size; ++i) {
      context_threads_[i]->client_context->TryCancel();
      context_threads_[i]->is_thread_cancelled = true;
    }
    for (size_t i = new_size; i < old_size; ++i) {
      context_threads_[i]->thread.join();
    }
    context_threads_.resize(new_size);
  } else {
    context_threads_.resize(new_size);
    for (size_t i = old_size; i < new_size; ++i) {
      context_threads_[i] = std::make_unique<ContextThread>(fn_);
    }
  }
}

void ResizableTaskPool::CancelAll() {
  for (auto& context_thread : context_threads_) {
    context_thread->is_thread_cancelled = true;
  }
}

void ResizableTaskPool::JoinAll() {
  for (auto& context_thread : context_threads_) {
    context_thread->thread.join();
  }
}

}  // namespace perfetto::bigtrace
