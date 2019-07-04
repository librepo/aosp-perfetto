#!/bin/bash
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

set -eux

# Should code live in this script or in the PERFETTO_TEST_ENTRYPT script?
# You might argue: after all they are both part of the same repo? The difference
# is in temporal pinning.
# Code in this script is part of the Docker image, which is manually pushed
# on the VMs. Everything in here is orthogonal to the evolution of the repo.
# Everything from PERFETTO_TEST_ENTRYPT instead will reflect the state of the
# repo at the point in time of the checkout. Think to backfills.
# Things like script that upload performance data to dashboarads should probably
# be in the docker image. Things that depend on build artifacts should probably
# come from the repo.

# Print env vars for debugging. They contain GN args and entrypoint.
env

# /ramdisk is mounted on tmpfs (see the docker run command in job_runner.py)
cd /ramdisk
git init
git remote add origin https://android.googlesource.com/platform/external/perfetto.git
git fetch -q origin $PERFETTO_TEST_GIT_REF
git checkout -q FETCH_HEAD

PREBUILTS_ARCHIVE=/cache/buildtools-$(date +%Y-%m-%d).tar.lz4

# Clear stale buildtools caches after 24h.
(echo /cache/buildtools-* | grep -v $PREBUILTS_ARCHIVE | xargs rm -f) || true

if [ -f $PREBUILTS_ARCHIVE ]; then
  lz4 -d $PREBUILTS_ARCHIVE | tar xf -
  git reset --hard  # Just in case some versioned file gets overwritten.
fi

export CCACHE_UMASK=000
export CCACHE_DEPEND=1
export CCACHE_MAXSIZE=8G
export CCACHE_DIR=/cache/ccache
export CCACHE_SLOPPINESS=include_file_ctime,include_file_mtime
export CCACHE_COMPRESS=1
export CCACHE_COMPRESSLEVEL=4

# By defeault ccache uses the mtime of the compiler. This doesn't work because
# our compilers are hermetic and their mtime is the time when we run
# install-build-deps. Given that the toolchain is rolled via install-build-deps
# we use that file as an identity function for the compiler check.
export CCACHE_COMPILERCHECK=hash:$(shasum tools/install-build-deps)

mkdir -m 777 -p $CCACHE_DIR
export CCACHE_DEBUG=1  # TODO remove this. DNS

export PERFETTO_TEST_GN_ARGS="${PERFETTO_TEST_GN_ARGS} cc_wrapper=\"ccache\""

ccache --show-stats

$PERFETTO_TEST_ENTRYPT

# The code after this point will NOT run if the test fails (becaus of set -e).

ccache --show-stats

# Populate the cache on the first run. Do that atomically so in case of races
# one (random) worker wins. Only populate the cache from android builds which
# are a superset.
if [ ! -f $PREBUILTS_ARCHIVE ] && [ -f buildtools/ndk/.stamp ]; then
  TMPFILE=$(mktemp -p /cache).tar.lz4
  # Add only git-ignored dirs to the cache.
  git check-ignore buildtools/* | xargs tar c | lz4 -z - $TMPFILE
  mv $TMPFILE $PREBUILTS_ARCHIVE
fi
