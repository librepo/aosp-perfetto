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

#include "perfetto/ext/base/http/oauth2_client.h"

#include <string>

#include <stdio.h>
#include <stdlib.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/ext/base/unix_task_runner.h"

namespace perfetto {
namespace base {

namespace {

constexpr int kPort = 8091;
constexpr auto npos = StringView::npos;

// Extracts a string value from a flat JSON key-value dict.
std::string JsonExtract(StringView json, const char* key) {
  StackString<128> json_key("\"%s\":", key);
  size_t pos = json.find(json_key.c_str());
  if (pos == npos)
    return "";
  StringView value = json.substr(pos + json_key.len());

  // Trim left after the first ".
  pos = value.find('"');
  if (pos == npos)
    return "";
  value = value.substr(pos + 1);

  // Trim right up until the next ".
  pos = value.find('"');
  if (pos == npos)
    return "";
  value = value.substr(0, pos);
  return value.ToStdString();
};

Status CurlPOST(std::string* response,
                const std::string& url,
                std::initializer_list<std::string> post_args) {
  std::string curl_exe = "curl";

  Subprocess curl(
      {curl_exe, "--silent", "--show-error", "--fail", "-X", "POST"});
  for (const auto& arg : post_args) {
    curl.args.exec_cmd.emplace_back("-d");
    curl.args.exec_cmd.emplace_back(arg);
  }
  curl.args.exec_cmd.emplace_back(url);
  curl.args.stdout_mode = Subprocess::OutputMode::kBuffer;

  if (!curl.Call(/*timeout_ms=*/10000)) {
    return Status("Curl error " + std::to_string(curl.returncode()) + " on " +
                  url);
  }
  *response = curl.output();
  return OkStatus();
}

// A simple local webserver to receive the access code from the browser, after
// completing the initial signin flow.
class OauthLocalSrv : public HttpRequestHandler {
 public:
  OauthLocalSrv() : srv_(&task_runner_, this) {}
  ~OauthLocalSrv() override = default;

  void OnHttpRequest(const HttpRequest& req) override {
    size_t q = req.uri.find('?');
    if (q == npos) {
      status_ = Status("Failed to parse response: " + req.uri.ToStdString());
      return;
    }

    size_t code_start = req.uri.find("code=");
    if (code_start == npos) {
      status_ = Status("Failed to extact code from response: " +
                       req.uri.ToStdString());
      return;
    }
    StringView code = req.uri.substr(code_start + strlen("code="));
    size_t code_end = code.find('&');
    if (code_end != npos)
      code = code.substr(0, code_end);
    auth_code_ = code.ToStdString();

    req.conn->SendResponseAndClose("200 OK", {},
                                   "You can now close this window");
    srv_.Shutdown();
    task_runner_.PostTask([&] { task_runner_.Quit(); });
  }

  Status RunAndWaitForCode(std::string* auth_code) {
    srv_.Start(kPort);
    task_runner_.Run();  // Runs until the code is received and Quit is called.
    *auth_code = auth_code_;
    return status_;
  }

 private:
  UnixTaskRunner task_runner_;
  HttpServer srv_;
  Status status_;
  std::string auth_code_;
};

}  // namespace

OAuth2Client::OAuth2Client(std::string client_name,
                           std::string client_id,
                           std::string client_secret,
                           std::string scope)
    : client_name_(std::move(client_name)),
      client_id_(std::move(client_id)),
      client_secret_(std::move(client_secret)),
      scope_(std::move(scope)) {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  const char* home = getenv("USERPROFILE");
  const std::string slash = "\\";
#else
  const char* home = getenv("HOME");
  const std::string slash = "/";
#endif
  if (!home)
    return;
  std::string path(home);
  for (auto& p : {".local", "share", "perfetto"}) {
    path = path + slash + p;
    Mkdir(path);
  }
  path += slash + "oauth2-" + client_name_ + ".refresh_token";
  storage_path_ = path;
}

Status OAuth2Client::GetAccessAndRefreshToken(std::string auth_code) {
  // Clear the serialized refresh token if we are starting a new OAuth2 flow.
  if (!storage_path_.empty())
    remove(storage_path_.c_str());

  std::string curl_out;
  Status res =
      CurlPOST(&curl_out, "https://oauth2.googleapis.com/token",
               {
                   "client_id=" + client_id_,
                   "client_secret=" + client_secret_,
                   "redirect_uri=http://127.0.0.1:" + std::to_string(kPort),
                   "grant_type=authorization_code",
                   "code=" + auth_code,
               });

  if (!res.ok())
    return Status("Error exchanging the access token: " + res.message());

  StringView json(curl_out);

  access_token_ = JsonExtract(json, "access_token");
  if (access_token_.empty())
    return Status("Failed to obtain an access token");

  std::string refresh_tok = JsonExtract(json, "refresh_token");
  // In some cases the refresh token might be omitted (when the same token has
  // been used too many times and a new flow needs to be re-kicked).
  if (!refresh_tok.empty()) {
    ScopedFstream f = OpenFstream(storage_path_.c_str(), "w");
    if (f)
      fprintf(*f, "%s", refresh_tok.c_str());
  }

  return OkStatus();
}

Status OAuth2Client::GetAccessTokenFromRefreshToken(std::string refresh_token) {
  std::string curl_out;
  Status res = CurlPOST(&curl_out, "https://oauth2.googleapis.com/token",
                        {
                            "client_id=" + client_id_,
                            "client_secret=" + client_secret_,
                            "refresh_token=" + refresh_token,
                            "grant_type=refresh_token",
                        });
  if (!res.ok())
    return Status("Error exchanging the access token: " + res.message());
  StringView json(curl_out);
  access_token_ = JsonExtract(json, "access_token");
  if (access_token_.empty())
    return Status("Failed to obtain an access token");
  return OkStatus();
}

Status OAuth2Client::StartInteractiveConsentFlow(std::string* auth_code) {
  printf(
      "Open the URL below and follow the instructions: \n"
      "https://accounts.google.com/o/oauth2/v2/auth?"
      "client_id=%s&redirect_uri=http://127.0.0.1:%d"
      "&scope=%s&response_type=code\n",
      client_id_.c_str(), kPort, scope_.c_str());

  OauthLocalSrv srv;
  return srv.RunAndWaitForCode(auth_code);
}

Status OAuth2Client::Authenticate() {
  std::string refresh_token;
  ReadFile(storage_path_, &refresh_token);

  Status res;
  if (refresh_token.empty()) {
    std::string auth_code;
    PERFETTO_DLOG("Starting OAuth2 flow");
    res = StartInteractiveConsentFlow(&auth_code);
    if (!res.ok())
      return res;
    PERFETTO_DLOG("OAuth2: Getting Access token and refresh token");
    return GetAccessAndRefreshToken(auth_code);
  } else {
    PERFETTO_DLOG("Using refresh token %s", refresh_token.c_str());
    Status res = GetAccessTokenFromRefreshToken(refresh_token);
    if (!res.ok() && !storage_path_.empty())
      remove(storage_path_.c_str());
    return res;
  }
}

}  // namespace base
}  // namespace perfetto
