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

# This is used to refer to deps within perfetto's BUILD files.
# In standalone and bazel-based embedders // is fine, because perfetto has its
# own repository. In google3, instead, this needs to be overridden to
# //third_party/perfetto because perfetto won't have its own repository there.
# Just using @perfetto// doesn't seem an option. Bazel treats @perfetto//:xxx
# and //:xxx differently for the sake of visibility rules.
PERFETTO_ROOT = "//"

# These variables map dependencies to perfetto third-party projects. This is to
# allow perfetto embedders (e.g. gapid) and google3 to override paths and target
# names to their own third_party.
PERFETTO_3P_DEPS = struct(
    zlib = "@perfetto_dep_zlib//:zlib",
    jsoncpp = "@perfetto_dep_jsoncpp//:jsoncpp",
    linenoise = "@perfetto_dep_linenoise//:linenoise",
    sqlite = "@perfetto_dep_sqlite//:sqlite",
    sqlite_ext_percentile = "@perfetto_dep_sqlite//:sqlite_ext_percentile",
    protoc = "@com_google_protobuf//:protoc",
    protoc_lib = "@com_google_protobuf//:protoc_lib",
    protobuf_lite = "@com_google_protobuf//:protobuf_lite",
)

_default_deps = [ PERFETTO_ROOT + ":build_config_hdr" ]
_default_includes = [ "include" ]
_default_copts = []

# TODO(primiano): these should apply only to Linux/Android, not mac.
_default_linkopts = [ "-lrt", "-ldl" ]

# These functions allow the embedder to override default perfetto target configs
# (e.g. apply general copts).

def perfetto_proto_library(**kwargs):
  return native.proto_library(**kwargs)


def perfetto_cc_proto_library(**kwargs):
  return native.cc_proto_library(**kwargs)


def perfetto_java_proto_library(**kwargs):
  return native.java_proto_library(**kwargs)


def perfetto_cc_library(deps=[], copts=[], linkopts=[], includes=[], **kwargs):
    _deps = deps + _default_deps
    _copts = copts + _default_copts
    _includes = includes + _default_includes
    _linkopts = linkopts + _default_linkopts
    native.cc_library(deps=_deps, copts=_copts, includes=_includes,
                      linkopts=_linkopts, **kwargs)


def perfetto_cc_binary(deps=[], copts=[], linkopts=[], includes=[], **kwargs):
    _deps = deps + _default_deps
    _copts = copts + _default_copts
    _includes = includes + _default_includes
    _linkopts = linkopts + _default_linkopts
    native.cc_binary(deps=_deps, copts=_copts, includes=_includes,
                     linkopts=_linkopts, **kwargs)


# +----------------------------------------------------------------------------+
# | Rules to generate .{pbzero,ipc}.h from .proto-s with custom protoc plugins.|
# +----------------------------------------------------------------------------+


def _gen_cc_from_proto_using_custom_plugin_impl(ctx):
    proto_src = [f for dep in ctx.attr.deps for f in dep.proto.direct_sources]
    includes = [f for dep in ctx.attr.deps
                for f in dep.proto.transitive_imports.to_list()]

    proto_path = "."
    out_dir = str(ctx.genfiles_dir.path)
    strip_base_path = ""
    if ctx.label.workspace_root:
      # This path is hit when proto targets are built as @perfetto//:xxx instead
      # of //:xxx. This happens in embedder builds. In this case, workspace_root
      # == "external/perfetto" and we need to rebase protoc paths.
      proto_path = ctx.label.workspace_root
      out_dir += "/" + ctx.label.workspace_root
      strip_base_path = ctx.label.workspace_root + "/"

    out_files = []
    suffix = ctx.attr.suffix
    for src in proto_src:
        base_path = src.path[:-len(".proto")]
        if base_path.startswith(strip_base_path):
          base_path = base_path[len(strip_base_path):]
        out_files += [ctx.actions.declare_file(base_path + ".%s.h" % suffix)]
        out_files += [ctx.actions.declare_file(base_path + ".%s.cc" % suffix)]

    arguments = [
        "--plugin=protoc-gen-plugin=" + ctx.executable.plugin.path,
        "--plugin_out=wrapper_namespace=pbzero:" + out_dir,
        "--proto_path=" + proto_path,
    ]
    arguments += [src.path for src in proto_src]
    ctx.actions.run(
        inputs = proto_src + includes +  [ctx.executable.plugin],
        tools = [ctx.executable.plugin],
        outputs = out_files,
        executable = ctx.executable._protoc,
        arguments = arguments,
    )
    return [
        DefaultInfo(files = depset(out_files)),
        OutputGroupInfo(
           cc = depset([f for f in out_files if f.path.endswith(".cc")]),
           h = depset([f for f in out_files if f.path.endswith(".h")]),
        ),
    ]


_gen_cc_from_proto_using_custom_plugin = rule(
    attrs = {
        "deps": attr.label_list(
            mandatory = True,
            allow_empty = False,
            providers = ["proto"],
        ),
        "plugin": attr.label(
            executable = True,
            mandatory = True,
            cfg = "host",
        ),
        "suffix": attr.string(
          mandatory=True,
        ),
        "_protoc": attr.label(
            default = Label(PERFETTO_3P_DEPS.protoc),
            executable = True,
            cfg = "host",
        ),
    },
    output_to_genfiles = True,
    implementation = _gen_cc_from_proto_using_custom_plugin_impl,
)

# Generates .pbzero.{cc,h} from .proto(s). We deliberately do NOT generate
# conventional .pb.{cc,h} from here as protozero gen sources do not have any
# dependency on libprotobuf.
def perfetto_cc_protozero_library(name, deps, **kwargs):
  _gen_cc_from_proto_using_custom_plugin(
    name = name + "_src",
    deps = deps,
    suffix = "pbzero",
    plugin = PERFETTO_ROOT + ":protozero_plugin",
  )

  native.filegroup(
    name = name + "_h",
    srcs = [":" + name + "_src"],
    output_group = "h",
  )

  perfetto_cc_library(
    name = name,
    srcs = [":" + name + "_src"],
    hdrs = [":" + name + "_h"],
    deps = [PERFETTO_ROOT + ":libprotozero"],
    **kwargs
  )


# Generates .ipc.{cc,h} and .pb.{cc.h} from .proto(s). The IPC sources depend
# on .pb.h so we need to generate also the standard protobuf sources here.
def perfetto_cc_ipc_library(name, deps, **kwargs):
  # Takes care of generating .pb.{cc,h}.
  perfetto_cc_proto_library(name = name + "_pb", deps=deps)

  # Generates .ipc.{cc,h}.
  _gen_cc_from_proto_using_custom_plugin(
    name = name + "_src",
    deps = deps,
    suffix = "ipc",
    plugin = PERFETTO_ROOT + ":ipc_plugin",
  )

  native.filegroup(
    name = name + "_h",
    srcs = [":" + name + "_src"],
    output_group = "h",
  )

  perfetto_cc_library(
    name = name,
    srcs = [":" + name + "_src"],
    hdrs = [":" + name + "_h"],
    deps = [
      ":" + name + "_pb",
      PERFETTO_ROOT + ":perfetto_ipc",  # Generated .ipc.{cc,h} depend on this.
      PERFETTO_3P_DEPS.protobuf_lite,  # Generated .pb.{cc,h} depend on this.
    ],
    **kwargs
  )
