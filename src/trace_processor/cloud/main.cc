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

#include <fcntl.h>
#include <cerrno>
#include <cstddef>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/protozero/scattered_heap_buffer.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

// // class FileReaderImpl : public Environment::FileReader {
// //  public:
// //   FileReaderImpl(base::TaskRunner* task_runner,
// //                  const std::string& path,
// //                  FileReader::Callback* callback);
// //   ~FileReaderImpl() override;

// //   void ReadNext() override;

// //  private:
// //   void ReadNextInternal();
// //   void AddWatch();
// //   void RemoveWatch();

// //   base::TaskRunner* task_runner_ = nullptr;
// //   std::string path_;
// //   FileReader::Callback* callback_ = nullptr;

// //   bool fd_watch_set_ = false;
// //   base::ScopedFile file;

// //   base::WeakPtrFactory<FileReaderImpl> weak_ptr_factory_{this};
// // };

// // FileReaderImpl::FileReaderImpl(base::TaskRunner* task_runner,
// //                                const std::string& path,
// //                                FileReader::Callback* callback)
// //     : task_runner_(task_runner), path_(path), callback_(callback) {}

// // FileReaderImpl::~FileReaderImpl() {
// //   RemoveWatch();
// // }

// // void FileReaderImpl::ReadNext() {
// //   if (!file) {
// //     file = base::OpenFile(path_, O_RDONLY | O_NONBLOCK);
// //     if (!file) {
// //       callback_->OnFileReaderError(
// //           base::ErrStatus("Unable to open file %s", path_.c_str()));
// //       return;
// //     }
// //   }
// //   ReadNextInternal();
// // }

// // void FileReaderImpl::ReadNextInternal() {
// //   // Make sure we don't read the file without being asked.
// //   RemoveWatch();

// //   std::string data;
// //   data.resize(1024);
// //   ssize_t res = base::Read(file.get(), data.data(), data.size());
// //   if (res < 0) {
// //     if (base::IsAgain(errno)) {
// //       // Add a watch on this fd to try and read this non-blocking.
// //       AddWatch();
// //       return;
// //     }
// //     callback_->OnFileReaderError(
// //         base::ErrStatus("Error while reading file %s (errno %d: %s)",
// //                         path_.c_str(), errno, strerror(errno)));
// //     return;
// //   }
// //   data.resize(static_cast<size_t>(res));
// //   callback_->OnFileRead(path_, std::move(data));
// // }

// // class EnvironmentImpl : public Environment {
// //  public:
// //   explicit EnvironmentImpl(base::TaskRunner* task_runner);

// //   std::unique_ptr<FileReader> ReadFile(const std::string& path,
// //                                        FileReader::Callback* callback)
// override;
// //   void SpawnDetachedThread(std::function<void()>) override;

// //  private:
// //   base::TaskRunner* task_runner_ = nullptr;
// // };

class HttpHandler : public base::HttpRequestHandler {
 public:
  explicit HttpHandler(std::unique_ptr<ManagerSession> session);

 private:
  void OnHttpRequest(const base::HttpRequest&) override;

  // void SendRpcChunk(const void* data, uint32_t len);

  std::unique_ptr<ManagerSession> session_;
  base::HttpServerConnection* conn_;
};

HttpHandler::HttpHandler(std::unique_ptr<ManagerSession> session)
    : session_(std::move(session)) {}

void HttpHandler::OnHttpRequest(const base::HttpRequest& req) {
  if (req.uri != "/rpc") {
    req.conn->SendResponseAndClose("404 Not Found");
    return;
  }

  // This is the default. Overridden by the /rpc handler for chunked replies.
  char transfer_encoding_hdr[255] = "Transfer-Encoding: chunked";
  std::initializer_list<const char*> headers = {
      "Cache-Control: no-cache",               //
      "Content-Type: application/x-protobuf",  //
      transfer_encoding_hdr,                   //
  };
  req.conn->SendResponseHeaders("200 OK", headers,
                                base::HttpServerConnection::kOmitContentLength);

  conn_ = nullptr;
}

// void HttpHandler::SendRpcChunk(const void* data, uint32_t len) {
//   PERFETTO_CHECK(conn_);
//   if (data == nullptr) {
//     // Unrecoverable RPC error case.
//     conn_->SendResponseBody("0\r\n\r\n", 5);
//     conn_->Close();
//     return;
//   }
//   base::StackString<32> chunk_hdr("%x\r\n", len);
//   conn_->SendResponseBody(chunk_hdr.c_str(), chunk_hdr.len());
//   conn_->SendResponseBody(data, len);
//   conn_->SendResponseBody("\r\n", 2);
// }

// template <typename T>
// class BlockingGet {
//  public:
//   BlockingGet(base::UnixTaskRunner* task_runner,
//               base::Pollable<T>* future,
//               T* value)
//       : task_runner_(task_runner), future_(future), value_(value) {}

//   void Start() {
//     task_runner_->PostTask([this] { GetOrSchedule(); });
//   }

//  private:
//   void GetOrSchedule() {
//     base::PollResult<T> res = future_->Poll(context_);
//     if (!res.IsPending()) {
//       *value_ = std::move(res.item());
//       task_runner_->Quit();
//       return;
//     }
//     for (base::PlatformHandle fd : interested_) {
//       task_runner_->AddFileDescriptorWatch(fd, [this, fd]() { OnFdReady(fd);
//       });
//     }
//   }

//   void OnFdReady(base::PlatformHandle fd) {
//     for (base::PlatformHandle remove_fd : interested_) {
//       task_runner_->RemoveFileDescriptorWatch(remove_fd);
//     }
//     interested_.clear();
//     ready_ = {fd};
//     GetOrSchedule();
//   }

//   base::UnixTaskRunner* task_runner_;
//   base::Pollable<T>* future_;
//   T* value_;

//   base::FlatSet<base::PlatformHandle> interested_;
//   base::FlatSet<base::PlatformHandle> ready_;

//   base::PollContext context_{&interested_, &ready_};
// };

// template <typename T>
// T BlockOn(base::UnixTaskRunner* task_runner, base::Future<T> future) {
//   T value;
//   BlockingGet<T> get(task_runner, &future, &value);
//   get.Start();
//   task_runner->Run();
//   return value;
// }

base::Status WorkerMain(int, char**) {
  base::UnixTaskRunner task_runner;
  std::unique_ptr<Worker> worker = Worker::CreateInstance("test", {}, nullptr);
  std::unique_ptr<TraceAssigner> assinger =
      TraceAssigner::CreateInstance({worker.get()});

  std::vector<std::unique_ptr<Worker>> workers;
  workers.emplace_back(std::move(worker));

  std::unique_ptr<Manager> manager =
      Manager::CreateInstance(std::move(workers), std::move(assinger));
  // std::unique_ptr<ManagerSession> session =
  //     BlockOn(&task_runner, manager->NewSession());

  HttpHandler handler(nullptr);
  base::HttpServer server(&task_runner, nullptr);
  server.Start(9000);
  task_runner.Run();
  return base::OkStatus();
}

}  // namespace
}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

int main(int argc, char** argv) {
  auto status = perfetto::trace_processor::cloud::WorkerMain(argc, argv);
  if (!status.ok()) {
    PERFETTO_ELOG("%s", status.c_message());
    return 1;
  }
  return 0;
}
