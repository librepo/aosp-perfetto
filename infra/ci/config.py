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
GERRIT_POLL_SEC = 15

PROJECT = 'perfetto-ci'
DB = 'https://%s.firebaseio.com/ci' % PROJECT
DOCKER_IMG = 'eu.gcr.io/perfetto-ci/sandbox'
CI_SITE = 'https://testing-dot-perfetto-ci.appspot.com'
JOB_TIMEOUT_SEC = 60 * 30
LOGS_TTL_DAYS = 15
SKIP_GERRIT_VOTING = False
TRUSTED_EMAILS = '^.*@(google.com|chromium.org)$'

# Only variables starting with PERFETTO_ are propagated into the sandbox.
JOB_CONFIGS = {
  'linux-clang-x86_64-debug': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=true is_hermetic_clang=false',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-clang-x86_64-tsan': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false is_tsan=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-clang-x86_64-msan': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false is_msan=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-clang-x86_64-asan_lsan': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false is_asan=true is_lsan=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-gcc7-x86_64-release': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false is_clang=false use_custom_libcxx=false cc="gcc-7" cxx="g++-7"',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'android-clang-arm-release': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false target_os="android" target_cpu="arm"',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'android-clang-arm-asan': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false target_os="android" target_cpu="arm" is_asan=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'linux-clang-x86_64-libfuzzer': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false is_fuzzer=true is_asan=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'ui-clang-x86_64-release': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=false',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'ui-clang-x86_64-debug': {
    'PERFETTO_TEST_GN_ARGS': 'is_debug=true',
    'PERFETTO_TEST_ENTRYPT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
}
