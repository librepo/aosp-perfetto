# Copyright (C) 2017 The Android Open Source Project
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

deploy:
	gcloud app deploy app.yaml --project perfetto-ci


testdeploy:
	gcloud app deploy app.yaml --project perfetto-ci --version testing --no-promote

test:
	dev_appserver.py \
		--appidentity_email_address appengine-testing-devserver@perfetto-ci.iam.gserviceaccount.com \
		--appidentity_private_key_path ~/Downloads/perfetto-devappserver.pem \
		app.yaml

.PHONY: deploy test testdeploy
