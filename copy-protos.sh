#!/bin/sh

OUTDIR="include/perfetto/public/protos/"

ninja -C out/ycm/ protos/perfetto/trace:non_minimal_c
ninja -C out/ycm/ protos/perfetto/common:c
ninja -C out/ycm/ protos/perfetto/config:c
ninja -C out/ycm/ protos/perfetto/config/track_event:c

LIST="`find include/perfetto/public/protos/ -name '*.pzc.h' -printf '%P\n'`"

for i in $LIST; do
  clang-format <out/ycm/gen/protos/perfetto/"$i" >$OUTDIR/"$i"
done
