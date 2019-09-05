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

load("@perfetto_cfg//:perfetto_cfg.bzl", "PERFETTO_CONFIG")

# +----------------------------------------------------------------------------+
# | Base C++ rules.                                                            |
# +----------------------------------------------------------------------------+

def _default_args():
    return {
        "deps": [ PERFETTO_CONFIG.root + ":build_config_hdr" ],
        "copts": [],
        "includes": [ "include" ],
        "linkopts": []
    }

def perfetto_cc_library(**kwargs):
    args = _merge_dicts(_default_args(), PERFETTO_CONFIG.extra_cc_library_rules,
                        kwargs)
    return native.cc_library(**args)


def perfetto_cc_binary(**kwargs):
    args = _merge_dicts(_default_args(), PERFETTO_CONFIG.extra_cc_binary_rules,
                        kwargs)
    return native.cc_binary(**args)


def _merge_dicts(*args):
    res = {}
    for arg in args:
        for k, v in arg.items():
            if type(v) == "string":
              res[k] = v
            elif type(v) == "list":
              res[k] = res.get(k, []) + v
            elif type(v) == "dict":
              res[k] = _merge_dicts(res.get(k, {}), v)
            else:
              fail("key type not supported: " + type(v))
    return res


# +----------------------------------------------------------------------------+
# | Proto-related rules                                                        |
# +----------------------------------------------------------------------------+

def perfetto_proto_library(**kwargs):
  return native.proto_library(**kwargs)


def perfetto_cc_proto_library(**kwargs):
  return native.cc_proto_library(**kwargs)


def perfetto_java_proto_library(**kwargs):
  return native.java_proto_library(**kwargs)

# Generates .pbzero.{cc,h} from .proto(s). We deliberately do NOT generate
# conventional .pb.{cc,h} from here as protozero gen sources do not have any
# dependency on libprotobuf.
def perfetto_cc_protozero_library(name, deps, **kwargs):
  _gen_cc_from_proto_using_custom_plugin(
    name = name + "_src",
    deps = deps,
    suffix = "pbzero",
    plugin = PERFETTO_CONFIG.root + ":protozero_plugin",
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
    deps = [PERFETTO_CONFIG.root + ":libprotozero"],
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
    plugin = PERFETTO_CONFIG.root + ":ipc_plugin",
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

      # Generated .ipc.{cc,h} depend on this.
      PERFETTO_CONFIG.root + ":perfetto_ipc",

      # Generated .pb.{cc,h} depend on this.
      PERFETTO_CONFIG.deps.protobuf_lite,
    ],
    **kwargs
  )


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
            default = Label(PERFETTO_CONFIG.deps.protoc),
            executable = True,
            cfg = "host",
        ),
    },
    output_to_genfiles = True,
    implementation = _gen_cc_from_proto_using_custom_plugin_impl,
)