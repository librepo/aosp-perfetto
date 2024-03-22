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

// A client for Oauth2 flows that uses the system's curl under the hoods.
// It handles the whole oauth2 flow:
// - The first time shows a URL the user is supposed to visit, that gathers
//   user consent via oauth2.google.com and retrieves the initial auth code.
// - The auth code is then exchanged for a pair of:
//   (1) access token (aka Bearer token)
//   (2) refresh token
// - The refresh token is stored in
//   ~/.local/share/perfetto/oauth2-${client_name}.refresh_token
// - On subsequent invokations, if the refresh_token file is present, the flow
//   is repeated silently, without involving user interaction, and a new
//   access token is obtained automatically from the refresh token.
class OAuth2Client {
 public:
  // client_name: is an arbitrary ASCII string. It only defines the name of the
  //    file in ~/.local/share/perfetto where the refresh_token is persisted.
  // client_id: the OAuth2 client id obtained from Google Cloud Console.
  // client_secret: the OAuth2 client secret obtained from Google Cloud Console.
  // scope: the OAuth2 scopes being requested (e.g.
  // "https://www.googleapis.com/auth/devstorage.read_only")
  // Google acknowledges that the client_id and client_secret are never secret
  // for desktop apps (they can always be exfiltrated using strings or tcpdump).
  // However Google Cloud policies require that they don't show up in clear in
  // open source repos, otherwise the key will get invalidated to prevent abuse.
  OAuth2Client(std::string client_name,
               std::string client_id,
               std::string client_secret,
               std::string scope);

  // Starts the OAuth2 flow. This will either:
  // - Show an interactive message that invites the user to open a URL and
  //   sign in into Google's OAuth2 consent screen.
  // - Silently refresh the access_token via curl.
  // When successful, access_token() will be available set and can be used to
  // buld the HTTP header "Authorization: Bearer $access_token" to then make
  // API requests via curl.
  Status Authenticate();
  const std::string& access_token() const { return access_token_; }

 private:
  // Starts the interactive flow. Prints on stdout a URL that the user should
  // visit, spins off a local HTTP webserver that retrieves the code.
  // Returns the OAuth2 authorization code into `auth_code` upon success.
  Status StartInteractiveConsentFlow(std::string* auth_code);

  // Exchanges an authorization code obtained via StartInteractiveConsentFlow()
  // For a pair of {access_token, refresh_token}.
  // The access_token can be used immediately to make curl requests. The
  // refresh_token will be stored in a file for future requests.
  Status GetAccessAndRefreshToken(std::string auth_code);

  // Exchanges a refresh token for a new access token.
  // This is invoked when starting the flow a 2nd time, when the
  // oauth2-xxx.refresh_token file is found on the filesystem.
  Status GetAccessTokenFromRefreshToken(std::string refresh_token);

  std::string const client_name_;
  std::string const client_id_;
  std::string const client_secret_;
  std::string const scope_;
  std::string access_token_;
  std::string storage_path_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_HTTP_OAUTH2_CLIENT_H_
