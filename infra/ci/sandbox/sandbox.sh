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

# Performs initialization that requires root, then runs the GitHub action runner
# as non-root.

set -eu
chmod 777 /ci/cache /ci/artifacts
chown perfetto.perfetto /ci/ramdisk
cd /ci/ramdisk
ls -A1 | xargs rm -rf

cat << EOF > /ci/run.sh
cd /opt/github-action-runner

# Configure the runner (replace with org or repo URL as required)
./config.sh --unattended --ephemeral --replace \
            --url "https://github.com/$GITHUB_REPO" \
            --token "$GITHUB_TOKEN"

# Run the GitHub Action Runner
GITHUB_TOKEN="" ./run.sh

EOF

chmod 755 /ci/run.sh

exec sudo -u perfetto -g perfetto -EH /ci/run.sh
