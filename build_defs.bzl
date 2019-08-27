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

# These functions allow the embedder to override default perfetto target configs
# (e.g. apply general copts).
def perfetto_proto_library(strip_import_prefix="", **kwargs):
  return native.proto_library(strip_import_prefix=strip_import_prefix, **kwargs)


def perfetto_cc_proto_library(**kwargs):
  return native.cc_proto_library(**kwargs)


def perfetto_java_proto_library(**kwargs):
  return native.java_proto_library(**kwargs)


def perfetto_cc_library(deps=[], copts=[], includes=[], **kwargs):
    _deps = deps + _default_deps
    _copts = copts + _default_copts
    _includes = includes + _default_includes
    native.cc_library(deps=_deps, copts=_copts, includes=_includes, **kwargs)


def perfetto_cc_binary(deps=[],  copts=[], includes=[], **kwargs):
    _deps = deps + _default_deps
    _copts = copts + _default_copts
    _includes = includes + _default_includes
    native.cc_binary(deps=_deps, copts=_copts, includes=_includes, **kwargs)


# +----------------------------------------------------------------------------+
# | Rules to generate .{pbzero,ipc}.h from .proto-s with custom protoc plugins.|
# +----------------------------------------------------------------------------+

# This is a gross hack but I don't know how else to deal with this. I suspect
# most of this starts from the fact that our protos imports are relative to the
# ./protos/ directory (e.g. import "perfetto/config/test_config.proto") instead
# of the repo root (e.g.  import "protos/perfetto/test_config.proto").
# This in turn requires to use strip_import_prefix="" (which, used from
# protos/BUILD, really reads as strip_import_prefix="protos").
# Using strip_import_prefix starts creating all these /_virtual_imports/ dirs
# in the bazel out. I suspect that's bazel trying to rebase the directory layout
# somehow. The problem is that everything falls apart when starting using
# /_virtual_imports/.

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

def _gen_cc_from_proto_using_custom_plugin_impl(ctx):
    proto_src = [f for dep in ctx.attr.deps for f in dep.proto.direct_sources]
    includes = [f for dep in ctx.attr.deps
                for f in dep.proto.transitive_imports.to_list()]

    # TODO: This is gross.
    proto_root = "/protos"
    if ctx.label.workspace_root:
        proto_root = "/" + ctx.label.workspace_root + proto_root
    out_dir = str(ctx.genfiles_dir.path + proto_root)

    out_files = []
    suffix = ctx.attr.suffix
    for src in proto_src:
        # This looks like perfetto/common/android_log_constants
        base_path = _path_ignoring_repository(src)[:-len(".proto")]
        out_files += [ctx.actions.declare_file(base_path + ".%s.h" % suffix)]
        out_files += [ctx.actions.declare_file(base_path + ".%s.cc" % suffix)]

    arguments = [
        "--plugin=protoc-gen-plugin=" + ctx.executable.plugin.path,
        "--plugin_out=wrapper_namespace=pbzero:" + out_dir,
    ]

    arguments += ["-I{0}={1}".format(_path_ignoring_repository(x), x.path)
                  for x in includes]
    arguments += [_path_ignoring_repository(src) for src in proto_src]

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
    plugin = PERFETTO_ROOT + ":src_protozero_protoc_plugin_protozero_plugin",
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
    plugin = PERFETTO_ROOT + ":src_ipc_protoc_plugin_ipc_plugin",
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
      PERFETTO_ROOT + ":src_ipc_ipc",  # Generated .ipc.{cc,h} depend on this.
      PERFETTO_3P_DEPS.protobuf_lite,  # Generated .pb.{cc,h} depend on this.
    ],

    # Without this we get a fatal error: 'perfetto/ipc/producer_port.ipc.h'
    # file not found, when building producer_port.ipc.cc.
    includes = [""],

    **kwargs
  )
