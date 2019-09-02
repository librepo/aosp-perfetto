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
