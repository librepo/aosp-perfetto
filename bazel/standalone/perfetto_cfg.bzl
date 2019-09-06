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

PERFETTO_CONFIG = struct(
  # This is used to refer to deps within perfetto's BUILD files.
  # In standalone and bazel-based embedders // is fine, because perfetto has its
  # own repository, so // would refer to that.
  # In google3, instead, this needs to be overridden to //third_party/perfetto
  # because perfetto won't have its own repository there.
  root = "//",

  # This allows the embedder to customize copts and other args passed to
  # cc_binary / cc_library etc.
  rules_override = struct(
    cc_binary = None,
    cc_library = None,
    proto_library = None,
    cc_proto_library = None,
    java_proto_library = None,
  ),

  # These variables map dependencies to perfetto third-party projects. This is
  # to allow perfetto embedders (e.g. gapid) and google3 to override paths and
  # target names to their own third_party.
  deps = struct(
    zlib = [ "@perfetto_dep_zlib//:zlib" ],
    jsoncpp = [ "@perfetto_dep_jsoncpp//:jsoncpp" ],
    linenoise = [ "@perfetto_dep_linenoise//:linenoise" ],
    sqlite = [ "@perfetto_dep_sqlite//:sqlite" ],
    sqlite_ext_percentile = [ "@perfetto_dep_sqlite_src//:sqlite_ext_percentile" ],
    protoc = [ "@com_google_protobuf//:protoc" ],
    protoc_lib = [ "@com_google_protobuf//:protoc_lib" ],
    protobuf_lite = [ "@com_google_protobuf//:protobuf_lite" ],
    protobuf_full = [ "@com_google_protobuf//:protobuf_full" ],
  ),
)
