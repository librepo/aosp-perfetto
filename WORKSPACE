workspace(name = "perfetto")

load("@bazel_tools//tools/build_defs/repo:http.bzl", "http_archive")

new_local_repository(
    name = "perfetto_dep_sqlite",
    path = "buildtools",
    build_file = "buildtools/sqlite.BUILD",
)

new_local_repository(
    name = "perfetto_dep_zlib",
    path = "buildtools",
    build_file = "buildtools/zlib.BUILD",
)

new_local_repository(
    name = "perfetto_dep_jsoncpp",
    path = "buildtools",
    build_file = "buildtools/jsoncpp.BUILD",
)

new_local_repository(
    name = "perfetto_dep_linenoise",
    path = "buildtools",
    build_file = "buildtools/linenoise.BUILD",
)

# +----------------------------------------------------------------------------+
# | Protobuf deps                                                              |
# +----------------------------------------------------------------------------+

# TODO(primiano): this should be
# local_repository(name = "com_google_protobuf", path = "buildtools/protobuf")
# but we need perfetto to update to protobuf v3.9.0 first.
http_archive(
    name = "com_google_protobuf",
    strip_prefix = "protobuf-3.9.0",
    urls = ["https://github.com/google/protobuf/archive/v3.9.0.tar.gz"],
    sha256 = "2ee9dcec820352671eb83e081295ba43f7a4157181dad549024d7070d079cf65",
)

load("@com_google_protobuf//:protobuf_deps.bzl", "protobuf_deps")
protobuf_deps()

# Without this protobuf.bzl fails. This seems an omission in protobuf_deps().
http_archive(
    name = "bazel_skylib",
    sha256 = "bbccf674aa441c266df9894182d80de104cabd19be98be002f6d478aaa31574d",
    strip_prefix = "bazel-skylib-2169ae1c374aab4a09aa90e65efe1a3aad4e279b",
    urls = ["https://github.com/bazelbuild/bazel-skylib/archive/2169ae1c374aab4a09aa90e65efe1a3aad4e279b.tar.gz"],
)
