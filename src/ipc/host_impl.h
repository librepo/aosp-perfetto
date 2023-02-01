/*
 * Copyright (C) 2017 The Android Open Source Project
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

#ifndef SRC_IPC_HOST_IMPL_H_
#define SRC_IPC_HOST_IMPL_H_

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "perfetto/ext/ipc/client_info.h"
#include "perfetto/ext/ipc/deferred.h"
#include "perfetto/ext/ipc/host.h"
#include "perfetto/ext/ipc/host_transport.h"
#include "src/ipc/buffered_frame_deserializer.h"

namespace perfetto {
namespace ipc {

class HostImpl : public Host, public HostTransport::EventListener {
 public:
  using AdoptSocketFuchsiaFunction = void(base::ScopedSocketHandle,
                                          std::function<bool(int)>);

  explicit HostImpl();
  ~HostImpl() override;

  // Host implementation.
  bool ExposeService(std::unique_ptr<Service>) override;
  void AdoptConnectedSocket_Fuchsia(
      base::ScopedSocketHandle,
      std::function<bool(int)> send_fd_cb) override;

  // HostTransport::EventListener implementation.
  void OnReceivedFrame(const ClientInfo&,
                       base::ScopedFile* received_fd,
                       const Frame&) override;
  void OnDisconnect(const ClientInfo& client) override;

  void set_transport(std::unique_ptr<HostTransport> host_transport) {
    host_transport_ = std::move(host_transport);
  }
  void set_adopt_socket_fuchsia_fn(
      std::function<AdoptSocketFuchsiaFunction> fn) {
    adopt_socket_fuchsia_fn_ = fn;
  }

 private:
  // Owns the per-client receive buffer (BufferedFrameDeserializer).
  struct ExposedService {
    ExposedService(ServiceID, const std::string&, std::unique_ptr<Service>);
    ~ExposedService();
    ExposedService(ExposedService&&) noexcept;
    ExposedService& operator=(ExposedService&&);

    ServiceID id;
    std::string name;
    std::unique_ptr<Service> instance;
  };

  HostImpl(const HostImpl&) = delete;
  HostImpl& operator=(const HostImpl&) = delete;

  bool Initialize(const char* socket_name);
  void OnBindService(ClientID, const Frame&);
  void OnInvokeMethod(const ClientInfo&,
                      base::ScopedFile* received_fd,
                      const Frame&);
  DeferredBase::CallbackResult
      ReplyToMethodInvocation(ClientID, RequestID, AsyncResult<ProtoMessage>);
  const ExposedService* GetServiceByName(const std::string&);

  std::unique_ptr<HostTransport> host_transport_;
  std::function<AdoptSocketFuchsiaFunction> adopt_socket_fuchsia_fn_;
  std::map<ServiceID, ExposedService> services_;
  ServiceID last_service_id_ = 0;
  base::WeakPtrFactory<HostImpl> weak_ptr_factory_;  // Keep last.
};

}  // namespace ipc
}  // namespace perfetto

#endif  // SRC_IPC_HOST_IMPL_H_
