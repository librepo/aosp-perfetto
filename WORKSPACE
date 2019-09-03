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

# Stuff that turned out to be unneeded. Remove it before landing.  // DNS
# http_archive(
#     name = "rules_cc",
#     sha256 = "35f2fb4ea0b3e61ad64a369de284e4fbbdcdba71836a5555abb5e194cf119509",
#     strip_prefix = "rules_cc-624b5d59dfb45672d4239422fa1e3de1822ee110",
#     urls = [
#         "https://mirror.bazel.build/github.com/bazelbuild/rules_cc/archive/624b5d59dfb45672d4239422fa1e3de1822ee110.tar.gz",
#         "https://github.com/bazelbuild/rules_cc/archive/624b5d59dfb45672d4239422fa1e3de1822ee110.tar.gz",
#     ],
# )

# http_archive(
#     name = "rules_proto",
#     sha256 = "602e7161d9195e50246177e7c55b2f39950a9cf7366f74ed5f22fd45750cd208",
#     strip_prefix = "rules_proto-97d8af4dc474595af3900dd85cb3a29ad28cc313",
#     urls = [
#         "https://mirror.bazel.build/github.com/bazelbuild/rules_proto/archive/97d8af4dc474595af3900dd85cb3a29ad28cc313.tar.gz",
#         "https://github.com/bazelbuild/rules_proto/archive/97d8af4dc474595af3900dd85cb3a29ad28cc313.tar.gz",
#     ],
# )
# load("@rules_cc//cc:repositories.bzl", "rules_cc_dependencies")
# rules_cc_dependencies()

# load("@rules_proto//proto:repositories.bzl", "rules_proto_dependencies", "rules_proto_toolchains")
# rules_proto_dependencies()
# rules_proto_toolchains()
