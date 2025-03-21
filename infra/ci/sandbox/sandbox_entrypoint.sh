#!/bin/bash
# Copyright (C) 2025 The Android Open Source Project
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

# Configure the runner (replace with org or repo URL as required)
cd github-action-runner

./config.sh --unattended --ephemeral --replace \
            --url "https://github.com/$GITHUB_REPO" \
            --token "$GITHUB_TOKEN"

trap unregister_on_exit SIGTERM

unregister_on_exit() {
  echo "Received SIGTERM. Removing Action runner..."
  kill $pid
  wait $pid
  ./config.sh remove
}

unset GITHUB_TOKEN

# Run the GitHub Action Runner
./run.sh &
pid=$!

wait $pid
