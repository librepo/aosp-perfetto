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
    name = "jsoncpp",
    hdrs = [
        "jsoncpp/include/json/reader.h",
        "jsoncpp/include/json/version.h",
        "jsoncpp/include/json/assertions.h",
        "jsoncpp/include/json/config.h",
        "jsoncpp/include/json/features.h",
        "jsoncpp/include/json/value.h",
        "jsoncpp/include/json/autolink.h",
        "jsoncpp/include/json/json.h",
        "jsoncpp/include/json/writer.h",
        "jsoncpp/include/json/forwards.h",
    ],
    defines = [
        "JSON_USE_EXCEPTION=0"
    ],
    includes = [
        "jsoncpp/include",
    ],
    srcs = [
        "jsoncpp/src/lib_json/json_batchallocator.h",
        "jsoncpp/src/lib_json/json_internalarray.inl",
        "jsoncpp/src/lib_json/json_internalmap.inl",
        "jsoncpp/src/lib_json/json_reader.cpp",
        "jsoncpp/src/lib_json/json_tool.h",
        "jsoncpp/src/lib_json/json_value.cpp",
        "jsoncpp/src/lib_json/json_valueiterator.inl",
        "jsoncpp/src/lib_json/json_writer.cpp",
    ],
    copts = [
        "-Ijsoncpp/src/lib_json",
    ],
    visibility = ["//visibility:public"],
)
