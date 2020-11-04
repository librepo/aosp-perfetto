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

#include <getopt.h>
#include <stdio.h>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/watchdog.h"
#include "perfetto/ext/traced/traced.h"
#include "perfetto/ext/tracing/ipc/default_socket.h"
#include "perfetto/ext/tracing/ipc/service_ipc_host.h"
#include "src/traced/service/builtin_producer.h"

#if PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
#define PERFETTO_SET_SOCKET_PERMISSIONS
#include <fcntl.h>
#include <grp.h>
#include <sys/stat.h>
#endif

#if PERFETTO_BUILDFLAG(PERFETTO_VERSION_GEN)
#include "perfetto_version.gen.h"
#else
#define PERFETTO_GET_GIT_REVISION() "unknown"
#endif

namespace perfetto {
namespace {
#if defined(PERFETTO_SET_SOCKET_PERMISSIONS)
void SetSocketPermissions(const std::string& socket_name,
                          const std::string& group_name,
                          const std::string& mode_bits) {
  PERFETTO_CHECK(!socket_name.empty());
  PERFETTO_CHECK(!group_name.empty());
  struct group socket_group;
  struct group* result = nullptr;
  long buflen = sysconf(_SC_GETGR_R_SIZE_MAX);
  std::vector<char> buf(static_cast<size_t>(buflen), '\0');
  // Query the group ID of |group|.
  if (PERFETTO_EINTR(getgrnam_r(group_name.c_str(), &socket_group, buf.data(),
                                buf.size(), &result)) == -1) {
    PERFETTO_FATAL("Failed to get group information of %s ",
                   group_name.c_str());
  }

  // Pass -1 for user ID to only change the group ownership.
  if (PERFETTO_EINTR(chown(socket_name.c_str(), static_cast<uid_t>(-1),
                           socket_group.gr_gid)) == -1) {
    PERFETTO_FATAL("Failed to set group ownership of the %s ",
                   socket_name.c_str());
  }

  // |mode| accepts values like "0660" as "rw-rw----" permission bits.
  auto mode_value = base::StringToInt32(mode_bits, 8);
  if (!(mode_bits.size() == 4 && mode_value.has_value())) {
    PERFETTO_FATAL(
        "The chmod option must be a 4-digit octal number, e.g. 0660");
  }
  if (PERFETTO_EINTR(chmod(socket_name.c_str(),
                           static_cast<mode_t>(mode_value.value()))) == -1) {
    PERFETTO_FATAL("Failed to set mode bits for the socket %s",
                   socket_name.c_str());
  }
}
#endif  // defined(PERFETTO_SET_SOCKET_PERMISSIONS)

void PrintUsage(const char* prog_name) {
  PERFETTO_ELOG(R"(
Usage: %s [option] ...
Options and arguments
  --version : print the version number and exit.
  --producer-socket-group <group> : changes the group ownership of the producer
                                    socket to <group>
  --producer-socket-mode <mode> : sets the permission mode bits of the producer
                                  socket to <mode> (e.g. 0660)
  --consumer-socket-group <group> : changes the group ownership of the consumer
                                    socket to <group>
  --consumer-socket-mode <mode> : sets the permission mode bits of the consumer
                                  socket to <mode> (e.g. 0660)
Example: %s --producer-socket-group traced-producer --producer-socket-mode 0660
Note: the socket group and mode options must be specified together for a socket.
)",
                prog_name, prog_name);
}
}  // namespace

int __attribute__((visibility("default"))) ServiceMain(int argc, char** argv) {
  enum LongOption {
    OPT_VERSION = 1000,
    OPT_PRODUCER_SOCKET_GROUP = 1001,
    OPT_PRODUCER_SOCKET_MODE = 1002,
    OPT_CONSUMER_SOCKET_GROUP = 1003,
    OPT_CONSUMER_SOCKET_MODE = 1004,
  };

  static const struct option long_options[] = {
      {"version", no_argument, nullptr, OPT_VERSION},
      {"producer-socket-group", required_argument, nullptr,
       OPT_PRODUCER_SOCKET_GROUP},
      {"producer-socket-mode", required_argument, nullptr,
       OPT_PRODUCER_SOCKET_MODE},
      {"consumer-socket-group", required_argument, nullptr,
       OPT_CONSUMER_SOCKET_GROUP},
      {"consumer-socket-mode", required_argument, nullptr,
       OPT_CONSUMER_SOCKET_MODE},
      {nullptr, 0, nullptr, 0}};

  std::string producer_socket_group, consumer_socket_group,
      producer_socket_mode, consumer_socket_mode;

  int option_index;
  for (;;) {
    int option = getopt_long(argc, argv, "", long_options, &option_index);
    if (option == -1)
      break;
    switch (option) {
      case OPT_VERSION:
        printf("%s\n", PERFETTO_GET_GIT_REVISION());
        return 0;
      case OPT_PRODUCER_SOCKET_GROUP:
        producer_socket_group = optarg;
        break;
      case OPT_PRODUCER_SOCKET_MODE:
        producer_socket_mode = optarg;
        break;
      case OPT_CONSUMER_SOCKET_GROUP:
        consumer_socket_group = optarg;
        break;
      case OPT_CONSUMER_SOCKET_MODE:
        consumer_socket_mode = optarg;
        break;
      default:
        PrintUsage(argv[0]);
        return 1;
    }
  }

  base::UnixTaskRunner task_runner;
  std::unique_ptr<ServiceIPCHost> svc;
  svc = ServiceIPCHost::CreateInstance(&task_runner);

  // When built as part of the Android tree, the two socket are created and
  // bound by init and their fd number is passed in two env variables.
  // See libcutils' android_get_control_socket().
  const char* env_prod = getenv("ANDROID_SOCKET_traced_producer");
  const char* env_cons = getenv("ANDROID_SOCKET_traced_consumer");
  PERFETTO_CHECK((!env_prod && !env_cons) || (env_prod && env_cons));
  bool started;
  if (env_prod) {
    base::ScopedFile producer_fd(atoi(env_prod));
    base::ScopedFile consumer_fd(atoi(env_cons));
    started = svc->Start(std::move(producer_fd), std::move(consumer_fd));
  } else {
    unlink(GetProducerSocket());
    unlink(GetConsumerSocket());
    started = svc->Start(GetProducerSocket(), GetConsumerSocket());
    // Group and mode bits should be specified together.
    PERFETTO_CHECK(producer_socket_group.empty() ==
                   producer_socket_mode.empty());
    PERFETTO_CHECK(consumer_socket_group.empty() ==
                   consumer_socket_mode.empty());

    if (!producer_socket_group.empty()) {
#if defined(PERFETTO_SET_SOCKET_PERMISSIONS)
      SetSocketPermissions(GetProducerSocket(), producer_socket_group,
                           producer_socket_mode);
#else
      PERFETTO_ELOG(
          "Setting socket permissions is not supported on this platform");
      return 1;
#endif
    }
    if (!consumer_socket_mode.empty()) {
#if defined(PERFETTO_SET_SOCKET_PERMISSIONS)
      SetSocketPermissions(GetConsumerSocket(), consumer_socket_group,
                           consumer_socket_mode);
#else
      PERFETTO_ELOG(
          "Setting socket permissions is not supported on this platform");
      return 1;
#endif
    }
  }

  if (!started) {
    PERFETTO_ELOG("Failed to start the traced service");
    return 1;
  }

  BuiltinProducer builtin_producer(&task_runner, /*lazy_stop_delay_ms=*/30000);
  builtin_producer.ConnectInProcess(svc->service());

  // Set the CPU limit and start the watchdog running. The memory limit will
  // be set inside the service code as it relies on the size of buffers.
  // The CPU limit is the generic one defined in watchdog.h.
  base::Watchdog* watchdog = base::Watchdog::GetInstance();
  watchdog->SetCpuLimit(base::kWatchdogDefaultCpuLimit,
                        base::kWatchdogDefaultCpuWindow);
  watchdog->Start();

  PERFETTO_ILOG("Started traced, listening on %s %s", GetProducerSocket(),
                GetConsumerSocket());
  task_runner.Run();
  return 0;
}

}  // namespace perfetto
