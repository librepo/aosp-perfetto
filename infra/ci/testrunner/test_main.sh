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

# Print env vars for debugging. They contain GN args and entrypoint.
env

# /ramdisk is mounted on tmpfs (see the docker run command in job_runner.py)
cd /ramdisk
git init
git remote add origin https://android.googlesource.com/platform/external/perfetto.git
git fetch origin $PERFETTO_TEST_GIT_REF
git checkout FETCH_HEAD
exec $PERFETTO_TEST_ENTRYPT