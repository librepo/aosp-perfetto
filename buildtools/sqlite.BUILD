filegroup(
    name = "headers",
    srcs = [
        "sqlite/sqlite3.h",
        "sqlite/sqlite3ext.h",
    ],
)

include_sqlite = [
    "sqlite",
]

sqlite_copts = [
    "-DSQLITE_THREADSAFE=0",
    "-DQLITE_DEFAULT_MEMSTATUS=0",
    "-DSQLITE_LIKE_DOESNT_MATCH_BLOBS",
    "-DSQLITE_OMIT_DEPRECATED",
    "-DSQLITE_OMIT_SHARED_CACHE",
    "-DHAVE_USLEEP",
    "-DHAVE_UTIME",
    "-DSQLITE_BYTEORDER=1234",
    "-DSQLITE_DEFAULT_AUTOVACUUM=0",
    "-DSQLITE_DEFAULT_MMAP_SIZE=0",
    "-DSQLITE_CORE",
    "-DSQLITE_TEMP_STORE=3",
    "-DSQLITE_OMIT_LOAD_EXTENSION",
    "-DSQLITE_OMIT_RANDOMNESS",
]

cc_library(
    name = "sqlite",
    hdrs = [":headers"],
    includes = include_sqlite,
    srcs = [
          "sqlite/sqlite3.c",
          "sqlite/sqlite3.h",
      ],
    copts = sqlite_copts,
    visibility = ["//visibility:public"],
)

cc_library(
    name = "sqlite_ext_percentile",
    srcs = [
        "sqlite_src/ext/misc/percentile.c",
        ":headers",
    ],
    copts = sqlite_copts,
    includes = include_sqlite,
    visibility = ["//visibility:public"],
)
