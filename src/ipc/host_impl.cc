/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/ipc/host_impl.h"

#include <algorithm>
#include <cinttypes>
#include <functional>
#include <memory>
#include <utility>

#include "perfetto/base/build_config.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/crash_keys.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "perfetto/ext/ipc/client_info.h"
#include "perfetto/ext/ipc/deferred.h"
#include "perfetto/ext/ipc/host_transport.h"
#include "perfetto/ext/ipc/service.h"
#include "perfetto/ext/ipc/service_descriptor.h"
#include "src/ipc/host_transport_unix_impl.h"

#include "protos/perfetto/ipc/wire_protocol.gen.h"

// TODO(primiano): put limits on #connections/uid and req. queue (b/69093705).

namespace perfetto {
namespace ipc {

// static
std::unique_ptr<Host> Host::CreateInstance(const char* socket_name,
                                           base::TaskRunner* task_runner) {
  std::unique_ptr<HostImpl> host(new HostImpl());
  std::unique_ptr<HostTransportUnixImpl> transport(
      new HostTransportUnixImpl(socket_name, task_runner, host.get()));
  if (!transport->sock() || !transport->sock()->is_listening())
    return nullptr;
  host->set_transport(std::move(transport));
  return std::unique_ptr<Host>(std::move(host));
}

// static
std::unique_ptr<Host> Host::CreateInstance(base::ScopedSocketHandle socket_fd,
                                           base::TaskRunner* task_runner) {
  std::unique_ptr<HostImpl> host(new HostImpl());
  std::unique_ptr<HostTransportUnixImpl> transport(
      new HostTransportUnixImpl(std::move(socket_fd), task_runner, host.get()));
  if (!transport->sock() || !transport->sock()->is_listening())
    return nullptr;
  host->set_transport(std::move(transport));
  return std::unique_ptr<Host>(std::move(host));
}

// static
std::unique_ptr<Host> Host::CreateInstance_Fuchsia(
    base::TaskRunner* task_runner) {
  std::unique_ptr<HostImpl> host(new HostImpl());
  std::unique_ptr<HostTransportUnixImpl> transport(
      new HostTransportUnixImpl(task_runner, host.get()));
  HostTransportUnixImpl* transport_ptr = transport.get();
  host->set_adopt_socket_fuchsia_fn(
      [transport_ptr](base::ScopedSocketHandle fd,
                      std::function<bool(int)> cb) {
        return transport_ptr->AdoptConnectedSocket_Fuchsia(std::move(fd),
                                                           std::move(cb));
      });
  host->set_transport(std::move(transport));
  return std::unique_ptr<Host>(std::move(host));
}

HostImpl::HostImpl() : weak_ptr_factory_(this) {}
HostImpl::~HostImpl() = default;

bool HostImpl::ExposeService(std::unique_ptr<Service> service) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  const std::string& service_name = service->GetDescriptor().service_name;
  if (GetServiceByName(service_name)) {
    PERFETTO_DLOG("Duplicate ExposeService(): %s", service_name.c_str());
    return false;
  }
  ServiceID sid = ++last_service_id_;
  ExposedService exposed_service(sid, service_name, std::move(service));
  services_.emplace(sid, std::move(exposed_service));
  return true;
}

void HostImpl::AdoptConnectedSocket_Fuchsia(
    base::ScopedSocketHandle connected_socket,
    std::function<bool(int)> send_fd_cb) {
  adopt_socket_fuchsia_fn_(std::move(connected_socket), std::move(send_fd_cb));
}

void HostImpl::OnReceivedFrame(const ClientInfo& client,
                               base::ScopedFile* received_fd,
                               const Frame& req_frame) {
  if (req_frame.has_msg_bind_service())
    return OnBindService(client.client_id(), req_frame);
  if (req_frame.has_msg_invoke_method())
    return OnInvokeMethod(std::move(client), received_fd, req_frame);

  PERFETTO_DLOG("Received invalid RPC frame from client %" PRIu64, client);
  Frame reply_frame;
  reply_frame.set_request_id(req_frame.request_id());
  reply_frame.mutable_msg_request_error()->set_error("unknown request");
  host_transport_->SendFrame(client.client_id(), reply_frame);
}

void HostImpl::OnDisconnect(const ClientInfo& client) {
  for (const auto& service_it : services_) {
    Service& service = *service_it.second.instance;
    service.client_info_ = client;
    service.OnClientDisconnected();
    service.client_info_ = ClientInfo();
  }
}

void HostImpl::OnBindService(ClientID client_id, const Frame& req_frame) {
  // Binding a service doesn't do anything major. It just returns back the
  // service id and its method map.
  const Frame::BindService& req = req_frame.msg_bind_service();
  Frame reply_frame;
  reply_frame.set_request_id(req_frame.request_id());
  auto* reply = reply_frame.mutable_msg_bind_service_reply();
  const ExposedService* service = GetServiceByName(req.service_name());
  if (service) {
    reply->set_success(true);
    reply->set_service_id(service->id);
    uint32_t method_id = 1;  // method ids start at index 1.
    for (const auto& desc_method : service->instance->GetDescriptor().methods) {
      Frame::BindServiceReply::MethodInfo* method_info = reply->add_methods();
      method_info->set_name(desc_method.name);
      method_info->set_id(method_id++);
    }
  }
  host_transport_->SendFrame(client_id, reply_frame);
}

void HostImpl::OnInvokeMethod(const ClientInfo& client,
                              base::ScopedFile* received_fd,
                              const Frame& req_frame) {
  const Frame::InvokeMethod& req = req_frame.msg_invoke_method();
  Frame reply_frame;
  ClientID client_id = client.client_id();
  RequestID request_id = req_frame.request_id();
  reply_frame.set_request_id(request_id);
  reply_frame.mutable_msg_invoke_method_reply()->set_success(false);
  auto svc_it = services_.find(req.service_id());
  if (svc_it == services_.end()) {
    return host_transport_->SendFrame(
        client_id, reply_frame);  // |success| == false by default.
  }

  Service* service = svc_it->second.instance.get();
  const ServiceDescriptor& svc = service->GetDescriptor();
  const auto& methods = svc.methods;
  const uint32_t method_id = req.method_id();
  if (method_id == 0 || method_id > methods.size())
    return host_transport_->SendFrame(client_id, reply_frame);

  const ServiceDescriptor::Method& method = methods[method_id - 1];
  std::unique_ptr<ProtoMessage> decoded_req_args(
      method.request_proto_decoder(req.args_proto()));
  if (!decoded_req_args)
    return host_transport_->SendFrame(client_id, reply_frame);

  Deferred<ProtoMessage> deferred_reply;
  base::WeakPtr<HostImpl> host_weak_ptr = weak_ptr_factory_.GetWeakPtr();
  if (!req.drop_reply()) {
    deferred_reply.Bind([host_weak_ptr, client_id,
                         request_id](AsyncResult<ProtoMessage> reply) {
      if (!host_weak_ptr) {
        // The reply came too late, the HostImpl has gone.
        return DeferredBase::CallbackResult::Handled();
      }
      return host_weak_ptr->ReplyToMethodInvocation(client_id, request_id,
                                                    std::move(reply));
    });
  }

  service->client_info_ = client;
  service->received_fd_ = received_fd;
  method.invoker(service, *decoded_req_args, std::move(deferred_reply));
  service->received_fd_ = nullptr;
  service->client_info_ = ClientInfo();
}

DeferredBase::CallbackResult HostImpl::ReplyToMethodInvocation(
    ClientID client_id,
    RequestID request_id,
    AsyncResult<ProtoMessage> reply) {
  Frame reply_frame;
  reply_frame.set_request_id(request_id);

  // TODO(fmayer): add a test to guarantee that the reply is consumed within the
  // same call stack and not kept around. ConsumerIPCService::OnTraceData()
  // relies on this behavior.
  auto* reply_frame_data = reply_frame.mutable_msg_invoke_method_reply();
  reply_frame_data->set_has_more(reply.has_more());
  if (reply.success()) {
    std::string reply_proto = reply->SerializeAsString();
    reply_frame_data->set_reply_proto(reply_proto);
    reply_frame_data->set_success(true);
  }
  host_transport_->SendFrame(client_id, reply_frame, reply.fd());
  return DeferredBase::CallbackResult::Handled();
}

const HostImpl::ExposedService* HostImpl::GetServiceByName(
    const std::string& name) {
  // This could be optimized by using another map<name,ServiceID>. However this
  // is used only by Bind/ExposeService that are quite rare (once per client
  // connection and once per service instance), not worth it.
  for (const auto& it : services_) {
    if (it.second.name == name)
      return &it.second;
  }
  return nullptr;
}

HostImpl::ExposedService::ExposedService(ServiceID id_,
                                         const std::string& name_,
                                         std::unique_ptr<Service> instance_)
    : id(id_), name(name_), instance(std::move(instance_)) {}

HostImpl::ExposedService::ExposedService(ExposedService&&) noexcept = default;
HostImpl::ExposedService& HostImpl::ExposedService::operator=(
    HostImpl::ExposedService&&) = default;
HostImpl::ExposedService::~ExposedService() = default;

}  // namespace ipc
}  // namespace perfetto
