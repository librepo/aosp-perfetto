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

#ifndef INCLUDE_PERFETTO_EXT_BASE_HTTP_DOWNLOAD_FROM_GOOGLE_STORAGE_H_
#define INCLUDE_PERFETTO_EXT_BASE_HTTP_DOWNLOAD_FROM_GOOGLE_STORAGE_H_

#include <string>

#include "perfetto/base/status.h"

namespace perfetto {
namespace base {

// Google acknowledges that the client_id and client_secret are never secret
// for desktop apps (they can always be exfiltrated using strings or tcpdump).
// However Google Cloud policies require that they don't show up in clear in
// open source repos, otherwise the key will get invalidated to prevent abuse.
struct OAuth2Creds {
  std::string client_id;
  std::string client_secret;
};

// Downloads an artifact from Google Cloud Storage via curl.
// Suports OAuth2 flows to authenticate for non-public resources.
Status DownloadFromGoogleStorage(std::string dst_path,
                                 std::string bucket_name,
                                 std::string object_name,
                                 std::string client_name,
                                 const OAuth2Creds* = nullptr);

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_HTTP_DOWNLOAD_FROM_GOOGLE_STORAGE_H_
