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

IMAGE=eu.gcr.io/perfetto-ci/worker
PROJECT=perfetto-ci
VM_NAME=perfetto-ci-worker
ZONE=us-central1-a
VM_TYPE=n1-standard-64
GCE_TEMPLATE=ci-worker-template
STARTUP_SCRIPT=gs://perfetto/ci/worker-startup-script/v2.sh
NUM_WORKERS_PER_VM=8
GCE_METADATA=startup-script-url=${STARTUP_SCRIPT},num-workers=${NUM_WORKERS_PER_VM},google-logging-enabled=true,google-monitoring-enabled=true

build: tmp/config.py tmp/common_utils.py
	docker build --rm --force-rm -t ${IMAGE} .
	rm -f tmp/*.py

push:
	docker push ${IMAGE}

tmp/config.py:
	cp -a ../config.py $@

tmp/common_utils.py:
	cp -a ../common_utils.py $@

stop:
	gcloud compute --quiet \
		--project $(PROJECT) \
		instances delete $(VM_NAME) \
		--zone $(ZONE)

start:
	gcloud compute --quiet \
		--project $(PROJECT) \
		instances create $(VM_NAME) \
		--zone $(ZONE) \
		--machine-type=${VM_TYPE} \
		--network=projects/perfetto-ci/global/networks/default \
		--network-tier=PREMIUM \
		--metadata=${GCE_METADATA} \
		--maintenance-policy=MIGRATE \
		--service-account=ci-worker@perfetto-ci.iam.gserviceaccount.com \
		--scopes=https://www.googleapis.com/auth/cloud-platform \
		--image=cos-stable-75-12105-77-0 \
		--image-project=cos-cloud \
		--boot-disk-size=80GB \
		--boot-disk-type=pd-ssd \
		--boot-disk-device-name=ci-worker-template

upload_startup_script:
	gsutil cp gce-startup-script.sh ${STARTUP_SCRIPT}
	gsutil acl ch -u AllUsers:R ${STARTUP_SCRIPT}

setup_template: upload_startup_script
	gcloud compute --quiet --project=$(PROJECT) \
		instance-templates delete --quiet ${GCE_TEMPLATE} || true
	gcloud compute --quiet --project=$(PROJECT) \
		instance-templates create ${GCE_TEMPLATE} \
		--machine-type=${VM_TYPE} \
		--network=projects/perfetto-ci/global/networks/default \
		--network-tier=PREMIUM \
		--metadata=${GCE_METADATA} \
		--maintenance-policy=MIGRATE \
		--service-account=ci-worker@perfetto-ci.iam.gserviceaccount.com \
		--scopes=https://www.googleapis.com/auth/cloud-platform \
		--image=cos-stable-75-12105-77-0 \
		--image-project=cos-cloud \
		--boot-disk-size=80GB \
		--boot-disk-type=pd-ssd \
		--boot-disk-device-name=ci-worker-template

stop_group:
	gcloud compute --quiet --project=$(PROJECT) \
		instance-groups managed delete ci-worker-group || true

start_group: stop_group setup_template
	gcloud compute --project=$(PROJECT) \
		instance-groups managed create ci-worker-group \
		--zones=us-central1-b,us-central1-c,us-central1-f,us-central1-a \
		--instance-redistribution-type=PROACTIVE \
		--base-instance-name=ci-worker-group \
		--template=ci-worker-template \
		--size=1
	gcloud beta compute --quiet --project=$(PROJECT) \
		instance-groups managed set-autoscaling "ci-worker-group" \
		--min-num-replicas "1" \
		--max-num-replicas "1" \
		--cool-down-period "60" \
		--stackdriver-metric-filter "resource.type = \"global\"" \
		--update-stackdriver-metric "custom.googleapis.com/perfetto-ci/ci_job_queue_len" \
		--stackdriver-metric-single-instance-assignment "4"

.PHONY: build push start stop
