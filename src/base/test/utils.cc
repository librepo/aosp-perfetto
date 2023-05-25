/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/base/test/utils.h"

#include <stdlib.h>

#include <memory>
#include <optional>

#include "perfetto/base/build_config.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/base/utils.h"
#include "src/base/test/test_task_runner.h"

namespace perfetto {
namespace base {

std::string GetTestDataPath(const std::string& path) {
  std::string self_path = GetCurExecutableDir();
  std::string full_path = self_path + "/../../" + path;
  if (FileExists(full_path))
    return full_path;
  full_path = self_path + "/" + path;
  if (FileExists(full_path))
    return full_path;
  // Fall back to relative to root dir.
  return path;
}

std::optional<uint16_t> GetRandomUnusedTcpPort(uint16_t min,
                                               uint16_t max,
                                               int attempts) {
  char host_and_port[32];
  int attempt = 0;
  std::unique_ptr<UnixSocket> srv;
  TestTaskRunner task_runner;
  UnixSocket::EventListener event_listener;

  uint16_t size = max - min + 1;

  uint16_t port = 0;
  do {
    port = min + static_cast<uint16_t>((rand() % size));
    base::SprintfTrunc(host_and_port, sizeof(host_and_port), "127.0.0.1:%d",
                       port);
    srv = UnixSocket::Listen(host_and_port, &event_listener, &task_runner,
                             SockFamily::kInet, SockType::kStream);
  } while ((!srv || !srv->is_listening()) && attempt++ < attempts);

  if (!srv->is_listening())
    return std::nullopt;

  if (srv)
    srv->Shutdown(false);

  return port;
}

}  // namespace base
}  // namespace perfetto
