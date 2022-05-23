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

#include "src/ipc/test/bound_socketpair.h"

namespace perfetto {
namespace ipc {
namespace {

BoundSocketPair CreateSocketPair(base::SockFamily sock_family) {
  auto pair = base::UnixSocketRaw::CreatePairPosix(sock_family,
                                                   base::SockType::kStream);
  return {pair.first.ReleaseFd(), pair.second.ReleaseFd()};
}

static bool was_initialized_ = false;

}  // namespace

BoundSocketPair& GetBoundSocketPair() {
  PERFETTO_DCHECK(was_initialized_);
  static BoundSocketPair socket_pair;
  return socket_pair;
}

void InitializeBoundSocketPair(base::SockFamily sock_family) {
  was_initialized_ = true;
  GetBoundSocketPair() = CreateSocketPair(sock_family);
}

}  // namespace ipc
}  // namespace perfetto
