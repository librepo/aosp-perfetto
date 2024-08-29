# Copyright (C) 2024 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

load("@perfetto_cfg//:perfetto_cfg.bzl", "PERFETTO_CONFIG")

cc_library(
    name = "expat",
    hdrs = glob(["lib/*.h"]),
    deps = [
        ":expat_impl",
    ],
    visibility = ["//visibility:public"],
)

cc_library(
    name = "expat_impl",
    srcs = [
      "lib/xmlparse.c",
      "lib/xmlrole.c",
      "lib/xmltok.c",
    ],
    hdrs = [
      "expat_config.h",
      "lib/ascii.h",
      "lib/asciitab.h",
      "lib/expat.h",
      "lib/expat_external.h",
      "lib/iasciitab.h",
      "lib/internal.h",
      "lib/latin1tab.h",
      "lib/nametab.h",
      "lib/siphash.h",
      "lib/utf8tab.h",
      "lib/winconfig.h",
      "lib/xmlrole.h",
      "lib/xmltok.h",
      "lib/xmltok_impl.c",
      "lib/xmltok_impl.h",
      "lib/xmltok_ns.c",
    ],
    copts = [
        "-DHAVE_EXPAT_CONFIG_H",
    ] + PERFETTO_CONFIG.deps_copts.expat,
    defines = [
        "XML_STATIC"
    ],
    includes = [
        ".",
        "lib",
    ],
)
