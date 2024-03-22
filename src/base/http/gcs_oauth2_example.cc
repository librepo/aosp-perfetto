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

#include <unistd.h>

#include "perfetto/ext/base/http/download_from_google_storage.h"

namespace {

// The scramble key is the last 3 parts of the hostname.
std::string GetScrambleKey() {
  char hostname[255]{};
  gethostname(hostname, sizeof(hostname));
  size_t dots = 3;
  for (size_t i = strlen(hostname); i > 0; i--) {
    if (hostname[i] == '.') {
      if (--dots == 0) {
        return std::string(&hostname[i + 1]);
      }
    }
  }
  return "";
}

std::string Scramble(const std::string& text, const std::string& key) {
  std::string res = text;
  for (size_t i = 0; i < text.length(); i++) {
    res[i] =
        static_cast<char>((text[i] - 32) ^ (key[i % key.length()] & 0x0f)) + 32;
  }
  return res;
}

}  // namespace

int main() {
  // As per https://developers.google.com/identity/protocols/oauth2/native-app
  // "Installed apps are distributed to individual devices, and it is assumed
  // that these apps cannot keep secrets."
  // Here we just do a poor man scrambling to avoid having them in clear in the
  // open source repo, as that violates terms and conditions of Google API keys
  // and causes laked keys found on GitHub to be auto-banned.
  // Note: this scrambling works only on Google machines, because the key is the
  // last part of the hostname.
  const char scrambled_client_id[] =
      ":9;1727=>=2:.kgn<iohi`|>n2h6|e;mfllbnci}p}i?`-nrp})h`hkikv|hqlmnzba{)"
      "ojc";
  const char scambled_client_secret[] = "D@AS^_\"KR:mJDYewFJbf4>|@5<G:MgHgrFe";

  perfetto::base::OAuth2Creds creds;
  std::string scramble_key = GetScrambleKey();
  PERFETTO_DLOG("Scramble key: %s", scramble_key.c_str());
  creds.client_id = Scramble(scrambled_client_id, scramble_key);
  creds.client_secret = Scramble(scambled_client_secret, scramble_key);

  std::string dst_path = "/tmp/is_internal_user.js";
  auto res = perfetto::base::DownloadFromGoogleStorage(
      dst_path,  //
      /*bucket_name=*/"perfetto-ui-internal",
      /*object_name=*/"is_internal_user.js",
      /*client_name=*/"trace_processor",  // Can be any arbitrary string
      /*creds=*/&creds);

  if (!res.ok()) {
    PERFETTO_ELOG("%s", res.c_message());
  } else {
    PERFETTO_ILOG("Downloaded into %s", dst_path.c_str());
  }
  return 0;
}
