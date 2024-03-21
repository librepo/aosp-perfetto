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

#include <stdio.h>

#include "perfetto/ext/base/http/download_from_google_storage.h"
#include "perfetto/ext/base/http/oauth2_client.h"
#include "perfetto/ext/base/subprocess.h"

namespace perfetto {
namespace base {

namespace {
constexpr char kOauth2Scope[] =
    "https://www.googleapis.com/auth/devstorage.read_only";
}
Status DownloadFromGoogleStorage(std::string dst_path,
                                 std::string bucket_name,
                                 std::string object_name,
                                 std::string client_name,
                                 const OAuth2Creds* creds) {
  remove(dst_path.c_str());
  Subprocess curl({"/usr/bin/curl"});
  auto& curl_args = curl.args.exec_cmd;
  if (creds) {
    OAuth2Client oauth2(client_name, creds->client_id, creds->client_secret,
                        kOauth2Scope);
    Status res = oauth2.Authenticate();
    if (!res.ok())
      return Status("OAuth2 error: " + res.message());
    curl_args.insert(curl_args.end(),
                     {"-H", "Authorization: Bearer " + oauth2.access_token()});
  }  // if (creds)

  std::string url = "https://commondatastorage.googleapis.com/" + bucket_name +
                    "/" + object_name;
  curl_args.insert(curl_args.end(), {
                                        "--silent",
                                        "--show-error",
                                        "--fail",
                                        "--create-dirs",
                                        "-o",
                                        dst_path,
                                        url,
                                    });
  curl.args.stderr_mode = Subprocess::OutputMode::kBuffer;
  curl.args.stdout_mode = Subprocess::OutputMode::kBuffer;
  if (!curl.Call(/*timeout_ms=*/10000))
    return Status("GCS fetch failed: " + curl.output());
  return OkStatus();
}

}  // namespace base
}  // namespace perfetto
