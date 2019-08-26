deps_aliases_ = struct(
    zlib = "@perfetto_dep_zlib//:zlib",
    jsoncpp = "@perfetto_dep_jsoncpp//:jsoncpp",
    linenoise = "@perfetto_dep_linenoise//:linenoise",
    sqlite = "@perfetto_dep_sqlite//:sqlite",
    sqlite_ext_percentile = "@perfetto_dep_sqlite//:sqlite_ext_percentile",
    protoc_lib = "@com_google_protobuf//:protoc_lib",
    protobuf_lite = "@com_google_protobuf//:protobuf_lite",
)

default_deps_ = [
  "@perfetto//:build_config_hdr"
]

default_copts_ = [
  # "-I.",
  # "-Iinclude",
]

default_includes_ = [
  "include"
]


def perfetto_dep(depname):
    return getattr(deps_aliases_, depname)


def perfetto_proto_library(name, srcs=[], visibility=[], deps=[]):
  return native.proto_library(name=name, srcs=srcs, deps=deps,
      visibility=visibility, strip_import_prefix="")


def perfetto_cc_proto_library(name, deps=[], visibility=[]):
  return native.cc_proto_library(name=name, deps=deps, visibility=visibility)


def perfetto_java_proto_library(name, deps=[], visibility=[]):
  return native.java_proto_library(name=name, deps=deps, visibility=visibility)


def perfetto_cc_library(deps=[], copts=[], includes=[], **kwargs):
    deps_ = deps + default_deps_
    copts_ = copts + default_copts_
    includes_ = includes + default_includes_
    native.cc_library(deps=deps_, copts=copts_, includes=includes_, **kwargs)


def perfetto_cc_binary(deps=[],  copts=[], includes=[], **kwargs):
    deps_ = deps + default_deps_
    copts_ = copts + default_copts_
    includes_ = includes + default_includes_
    native.cc_binary(deps=deps_, copts=copts_, includes=includes_, **kwargs)


def _path_ignoring_repository(f):
    # Bazel creates a _virtual_imports directory in case the .proto source files
    # need to be accessed at a path that's different from their source path:
    # https://github.com/bazelbuild/bazel/blob/0.27.1/src/main/java/com/google/devtools/build/lib/rules/proto/ProtoCommon.java#L289
    #
    # In that case, the import path of the .proto file is the path relative to
    # the virtual imports directory of the rule in question.
    virtual_imports = "/_virtual_imports/"
    if virtual_imports in f.path:
        return f.path.split(virtual_imports)[1].split("/", 1)[1]
    elif len(f.owner.workspace_root) == 0:
        # |f| is in the main repository
        return f.short_path
    else:
        # If |f| is a generated file, it will have "bazel-out/*/genfiles" prefix
        # before "external/workspace", so we need to add the starting
        # index of "external/workspace"
        return f.path[f.path.find(f.owner.workspace_root) +
                      len(f.owner.workspace_root) + 1:]

def _gen_cc_impl(ctx):
    proto_src = [f for dep in ctx.attr.deps for f in dep.proto.direct_sources]
    includes = [f for dep in ctx.attr.deps
                for f in dep.proto.transitive_imports.to_list()]
    proto_root = "/protos"
    if ctx.label.workspace_root:
        proto_root = "/" + ctx.label.workspace_root + proto_root
    out_dir = str(ctx.genfiles_dir.path + proto_root)

    out_files = []
    for src in proto_src:
        # This looks like perfetto/common/android_log_constants
        base_path = _path_ignoring_repository(src)[:-len(".proto")]
        out_files += [ctx.actions.declare_file(base_path + ".pbzero.h")]
        out_files += [ctx.actions.declare_file(base_path + ".pbzero.cc")]

    arguments = [
        "--plugin=protoc-gen-plugin=" + ctx.executable._plugin.path,
        "--plugin_out=wrapper_namespace=pbzero:" + out_dir,
    ]
    arguments += ["-I{0}={1}".format(_path_ignoring_repository(x), x.path)
                  for x in includes]
    arguments += [_path_ignoring_repository(src) for src in proto_src]

    ctx.actions.run(
        inputs = proto_src + includes +  [ctx.executable._plugin],
        tools = [ctx.executable._plugin],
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


protozero_plugin_ = "@perfetto//:src_protozero_protoc_plugin_protozero_plugin"
_gen_cc = rule(
    attrs = {
        "deps": attr.label_list(
            mandatory = True,
            allow_empty = False,
            providers = ["proto"],
        ),
        "_protoc": attr.label(
            default = Label("@com_google_protobuf//:protoc"),
            executable = True,
            cfg = "host",
        ),
        "_plugin": attr.label(
            default = Label(protozero_plugin_),
            executable = True,
            cfg = "host",
        ),
    },
    output_to_genfiles = True,
    implementation = _gen_cc_impl,
)

def perfetto_cc_protozero_library(name, deps, **kwargs):
  _gen_cc(
    name = name + "_src",
    deps = deps,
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
    includes = [""],
    deps = ["@perfetto//:libprotozero"],
    **kwargs
  )
