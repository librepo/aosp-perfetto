perfetto_deps = [
  "@perfetto//:build_config_hdr"
]

perfetto_copts = [
  # "-I.",
  # "-Iinclude",
]

perfetto_includes = [
  "include"
]

def perfetto_cc_library(deps=[], copts=[], includes=[], **kwargs):
    deps_ = deps + perfetto_deps
    copts_ = copts + perfetto_copts
    includes_ = includes + perfetto_includes
    native.cc_library(deps=deps_, copts=copts_, includes=includes_, **kwargs)

def perfetto_cc_binary(deps=[],  copts=[], includes=[], **kwargs):
    deps_ = deps + perfetto_deps
    copts_ = copts + perfetto_copts
    includes_ = includes + perfetto_includes
    native.cc_binary(deps=deps_, copts=copts_, includes=includes_, **kwargs)