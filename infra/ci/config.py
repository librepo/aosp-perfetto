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

GERRIT_HOST = 'android-review.googlesource.com'
GERRIT_PROJECT = 'platform/external/perfetto'

PROJECT = 'perfetto-ci'
DB = 'https://%s.firebaseio.com/ci' % PROJECT
DOCKER_IMG = 'asia.gcr.io/perfetto-ci/perfetto-ci'
JOB_TIMEOUT_SEC = 30
SKIP_GERRIT_VOTING = True

JOB_CONFIGS = {
  'linux-clang-x86_64-debug': {
    'GN_ARGS': 'is_debug=true is_hermetic_clang=false',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-clang-x86_64-tsan': {
    'GN_ARGS': 'is_debug=false is_tsan=true',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  # 'linux-clang-x86_64-msan': {
  #   'GN_ARGS': 'is_debug=false is_msan=true',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'linux-clang-x86_64-asan_lsan': {
  #   'GN_ARGS': 'is_debug=false is_asan=true is_lsan=true',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'linux-gcc7-x86_64-release': {
  #   'GN_ARGS': 'is_debug=false is_clang=false use_custom_libcxx=false cc="gcc-7" cxx="g++-7"',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'android-clang-arm-release': {
  #   'GN_ARGS': 'is_debug=false target_os="android" target_cpu="arm"',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'android-clang-arm-asan': {
  #   'GN_ARGS': 'is_debug=false target_os="android" target_cpu="arm" is_asan=true',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'linux_trusty-clang-x86_64-libfuzzer': {
  #   'GN_ARGS': 'is_debug=false is_fuzzer=true is_asan=true',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'ui-clang-x86_64-release': {
  #   'GN_ARGS': 'is_debug=false',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
  # 'ui-clang-x86_64-debug': {
  #   'GN_ARGS': 'is_debug=true',
  #   'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  # },
}
