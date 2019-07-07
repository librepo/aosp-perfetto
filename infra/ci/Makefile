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

include $(shell python config.py makefile)

COMMON_DEPS := Makefile *.py
GCE_LOCAL_STARTUP_SCRIPT := worker/gce-startup-script.sh
GCE_STARTUP_SCRIPT := gs://perfetto/ci/worker-startup-script/$(shell git hash-object ${GCE_LOCAL_STARTUP_SCRIPT} | cut -c 1-8)

build: .deps/build-worker .deps/build-sandbox

push: build
	docker push ${WORKER_IMG}
	docker push ${SANDBOX_IMG}

clean:
	rm -rf .deps

.deps/build-worker: worker/* ${COMMON_DEPS}
	mkdir -p worker/tmp
	cp -a config.py common_utils.py worker/tmp/
	docker build --rm --force-rm -t ${WORKER_IMG} worker
	rm -rf worker/tmp/
	touch $@

.deps/build-sandbox: sandbox/* ${COMMON_DEPS}
	docker build --rm --force-rm -t ${SANDBOX_IMG} sandbox
	touch $@

.deps/upload-startup-script: ${GCE_LOCAL_STARTUP_SCRIPT} ${COMMON_DEPS}
	gsutil -q cp -a public-read ${GCE_LOCAL_STARTUP_SCRIPT} ${GCE_STARTUP_SCRIPT}
	touch $@

.deps/gce-template: ${COMMON_DEPS} .deps/upload-startup-script
	gcloud compute --quiet --project=$(PROJECT) \
		instance-templates delete --quiet ${GCE_TEMPLATE} || true
	gcloud compute --quiet --project=$(PROJECT) \
		instance-templates create ${GCE_TEMPLATE} \
		--machine-type=${GCE_VM_TYPE} \
		--network=projects/perfetto-ci/global/networks/default \
		--network-tier=PREMIUM \
		--metadata='startup-script-url=${GCE_STARTUP_SCRIPT},num-workers=${NUM_WORKERS_PER_VM},google-logging-enabled=true,google-monitoring-enabled=true' \
		--maintenance-policy=MIGRATE \
		--service-account=gce-ci-worker@perfetto-ci.iam.gserviceaccount.com \
		--scopes=${GCE_SCOPES} \
		--image=cos-stable-75-12105-77-0 \
		--image-project=cos-cloud \
		--boot-disk-size=200GB \
		--boot-disk-type=pd-ssd \
		--boot-disk-device-name=ci-worker-template
	touch $@

stop-worker:
	gcloud compute --quiet \
		--project $(PROJECT) \
		instances delete $(GCE_VM_NAME) \
		--zone $(ZONE)

start-worker: .deps/gce-template
	gcloud compute --quiet \
		--project $(PROJECT) \
		instances create $(GCE_VM_NAME) \
		--zone $(ZONE) \
		--source-instance-template=${GCE_TEMPLATE}

stop-ctl:
		gcloud app instances delete \
		$(shell gcloud app instances list --project ${PROJECT} -v ${GAE_VERSION} -s default | tail -n1 | awk '{print $$3}') \
		--project ${PROJECT} -v ${GAE_VERSION} -s default -q

start-ctl:
	make -C controller deploy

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


# Debugging client to make OAuth2 authenticated requests manually.
cli:
	GOOGLE_APPLICATION_CREDENTIALS=test-credentials.json \
		python -i -c 'from common_utils import *; from config import *; SCOPES += ["https://www.googleapis.com/auth/firebase.database", "https://www.googleapis.com/auth/userinfo.email", "https://www.googleapis.com/auth/datastore"]'

rstop:
	ssh ci "docker ps | egrep 'worker|sandbox' | cut -c-16 | xargs docker rm -f" || true

rbuild:
	rsync -chva --force --delete . ci:/tmp/ci
	ssh ci 'sh -c " \
			mkdir -p /tmp/ci/worker/tmp; \
			cp -a /tmp/ci/config.py /tmp/ci/common_utils.py /tmp/ci/worker/tmp/; \
			docker build --rm --force-rm -t ${WORKER_IMG} /tmp/ci/worker; \
			docker build --rm --force-rm -t ${SANDBOX_IMG} /tmp/ci/sandbox; \
			"'

rstart:
	ssh ci "for i in \$$(seq 1); do docker run -d \
			-v /var/run/docker.sock:/var/run/docker.sock \
			-v /mnt/stateful_partition/artifacts:/mnt/stateful_partition/artifacts \
			--rm --name worker-\$${i} --hostname worker-\$${i} \
			--env SHARED_WORKER_CACHE=/mnt/disks/shared_worker_cache \
			--env ARTIFACTS_DIR=/mnt/stateful_partition/artifacts \
			--env VERBOSE=1 \
			--env SANDBOX_NETWORK_ARGS=\"--network sandbox --dns 8.8.8.8\" \
			${WORKER_IMG}; done"

rpush:
	gcloud auth print-access-token | ssh ci " docker login -u oauth2accesstoken --password-stdin https://eu.gcr.io"


.PHONY: build push stop-worker start-worker stop_group start_group cli


