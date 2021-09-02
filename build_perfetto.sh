#!/bin/bash

echo "running build_perfetto shell script!"
mkdir external/perfetto/out/e_perfetto
gn gen external/perfetto/out/e_perfetto/args.gn
ninja -j35 external/perfetto/out/e_perfetto/ perfetto_traced
strip external/perfetto/out/e_perfetto/perfetto_traced
