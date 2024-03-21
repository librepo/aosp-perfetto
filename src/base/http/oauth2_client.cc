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

#include <stdlib.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/http/http_server.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/ext/base/unix_task_runner.h"

namespace perfetto {
namespace base {

namespace {

constexpr int kPort = 9001;

// A simple local webserver to receive the access code from the browser, after
// completing the initial signin flow.
class OauthLocalSrv : public HttpRequestHandler {
 public:
  OauthLocalSrv() : srv_(&task_runner_, this) {}
  ~OauthLocalSrv() override = default;

  void OnHttpRequest(const HttpRequest& req) override {
    constexpr auto npos = StringView::npos;

    size_t q = req.uri.find('?');
    if (q == npos)
      return;

    size_t code_start = req.uri.find("code=");
    if (code_start == npos)
      return;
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

  std::string RunAndWaitForCode() {
    srv_.Start(kPort);
    task_runner_.Run();  // Runs until the code is received and Quit is called.
    return auth_code_;
  }

 private:
  UnixTaskRunner task_runner_;
  HttpServer srv_;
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
      scope_(std::move(scope)) {}

std::string OAuth2Client::GetStoragePath() {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN)
  const char* home = getenv("HOME");
  const std::string slash = "\\";
#else
  const char* home = getenv("HOME");
  const std::string slash = "/";
#endif
  PERFETTO_CHECK(home);
  std::string path(home);
  for (auto& p : {".local", "share", "perfetto"}) {
    path = path + slash + p;
    Mkdir(path);
  }
  path += slash + "oauth2_" + client_name_ + ".secret";
  return path;
}

std::string OAuth2Client::GetAccessCodeAndRefreshToken(std::string auth_code) {
}

void OAuth2Client::Authenticate() {
  std::string storage_path = GetStoragePath();
  PERFETTO_DLOG("path=|%s|", storage_path.c_str());
  std::string refresh_token;
  ReadFile(storage_path, &refresh_token);

  if (refresh_token.empty()) {
    printf(
        "Open the URL below and follow the instructions: \n"
        "https://accounts.google.com/o/oauth2/v2/auth?"
        "client_id=%s&redirect_uri=http://127.0.0.1:%d"
        "&scope=%s&response_type=code\n",
        client_id_.c_str(), kPort, scope_.c_str());

    OauthLocalSrv srv;
    std::string auth_code = srv.RunAndWaitForCode();



    // ScopedFstream f = OpenFstream(storage_path.c_str(), "w");
    // if (f)
    //   fprintf(*f, "%s", auth_code.c_str());
    // f.reset();


  }
}

void Oauth2Main() {
  OAuth2Client cli("trace_processor",

                   "CLIENT ID REDACTED",
                   "SECRET REDACTED",
                   "https://www.googleapis.com/auth/devstorage.read_only");

  cli.Authenticate();
}

}  // namespace base
}  // namespace perfetto

int main() {
  perfetto::base::Oauth2Main();
}