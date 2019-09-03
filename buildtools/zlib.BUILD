# Copyright (C) 2019 The Android Open Source Project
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

cc_library(
    name = "zlib",
    hdrs = [
        "zlib/zlib.h",
    ],
    includes = [ "zlib" ],
    copts = [
        "-DHAVE_HIDDEN",
        "-Izlib/src",
    ],
    srcs = [
        "zlib/src/adler32.c",
        "zlib/src/compress.c",
        "zlib/src/crc32.c",
        "zlib/src/crc32.h",
        "zlib/src/deflate.c",
        "zlib/src/deflate.h",
        "zlib/src/gzclose.c",
        "zlib/src/gzguts.h",
        "zlib/src/gzlib.c",
        "zlib/src/gzread.c",
        "zlib/src/gzwrite.c",
        "zlib/src/infback.c",
        "zlib/src/inffast.c",
        "zlib/src/inffast.h",
        "zlib/src/inffixed.h",
        "zlib/src/inflate.c",
        "zlib/src/inflate.h",
        "zlib/src/inftrees.c",
        "zlib/src/inftrees.h",
        "zlib/src/trees.c",
        "zlib/src/trees.h",
        "zlib/src/uncompr.c",
        "zlib/src/zconf.h",
        "zlib/src/zlib.h",
        "zlib/src/zutil.c",
        "zlib/src/zutil.h",
    ],
    visibility = ["//visibility:public"],
)
