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

#ifndef INCLUDE_PERFETTO_EXT_BASE_HTTP_OAUTH2_CLIENT_H_
#define INCLUDE_PERFETTO_EXT_BASE_HTTP_OAUTH2_CLIENT_H_

#include <string>

#include "perfetto/base/status.h"

namespace perfetto {
namespace base {

class OAuth2Client {
 public:
  OAuth2Client(std::string client_name,
               std::string client_id,
               std::string client_secret,
               std::string scope);

  Status Authenticate();
  const std::string& access_token() const { return access_token_; }

 private:
  Status SignInViaBrowser(std::string* auth_code);
  Status GetAccessAndRefreshToken(std::string auth_code);
  Status GetAccessTokenFromRefreshToken(std::string refresh_token);

  std::string client_name_;
  std::string client_id_;
  std::string client_secret_;
  std::string scope_;
  std::string access_token_;
  std::string storage_path_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_HTTP_OAUTH2_CLIENT_H_
