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

LOGLEVEL=info
VERSION=testing
PROJECT=perfetto-ci

INSTANCE_ID=$(shell gcloud app instances list --project ${PROJECT} -v ${VERSION} -s default | awk '{print $$3}')

lib/.stamp:
	pip install -t lib/ oauth2client httplib2
	touch $@

static/third_party/xterm-3.14.4.min.css:
	curl -so $@ https://cdnjs.cloudflare.com/ajax/libs/xterm/3.14.4/xterm.min.css

static/third_party/xterm-3.14.4.min.js:
	curl -so $@ https://cdnjs.cloudflare.com/ajax/libs/xterm/3.14.4/xterm.min.js

static/third_party/xterm-3.14.4-addon-search.min.js:
	curl -so $@ https://cdnjs.cloudflare.com/ajax/libs/xterm/3.14.4/addons/search/search.min.js

static/third_party/xterm-3.14.4-addon-fit.min.js:
	curl -so $@ https://cdnjs.cloudflare.com/ajax/libs/xterm/3.14.4/addons/fit/fit.min.js

static/third_party/mithril-1.1.6.min.js:
	curl -so $@ https://cdnjs.cloudflare.com/ajax/libs/mithril/1.1.6/mithril.min.js

static_3p: static/third_party/xterm-3.14.4.min.css static/third_party/xterm-3.14.4.min.js static/third_party/xterm-3.14.4-addon-search.min.js static/third_party/xterm-3.14.4-addon-fit.min.js static/third_party/mithril-1.1.6.min.js

deploy: static_3p lib/.stamp
	gcloud app deploy app.yaml queue.yaml \
		--project ${PROJECT} \
		-v ${VERSION} \
		--no-promote \
		--stop-previous-version

undeploy:
	gcloud app instances delete ${INSTANCE_ID} \
		--project ${PROJECT} -v ${VERSION} -s default -q

rstop:
	ssh ci "docker ps | grep perfetto | cut -c-16 | xargs docker rm -f" || true

rbuild:
	rsync -chva --force --delete .. ci:/tmp/docker
	ssh ci "cd /tmp/docker; \
	        mkdir worker/tmp; \
				  cp *.py worker/tmp/; \
					docker build --rm --force-rm -t eu.gcr.io/perfetto-ci/worker worker; \
					docker build --rm --force-rm -t eu.gcr.io/perfetto-ci/sandbox sandbox;"

rstart:
	ssh ci "for i in \$$(seq 8); do docker run -d -v /var/run/docker.sock:/var/run/docker.sock \
				  --rm --log-driver gcplogs --name worker-\$${i} --hostname worker-\$${i} \
					--env WORKER_CACHE_DIR=/mnt/disks/shared_worker_cache \
					--env SANDBOX_NETWORK_ARGS=\"--network sandbox --dns 8.8.8.8\" \
					eu.gcr.io/perfetto-ci/worker; done"

rpush:
	gcloud auth print-access-token | ssh ci " docker login -u oauth2accesstoken --password-stdin https://eu.gcr.io"
	ssh ci "for x in worker sandbox; do docker push eu.gcr.io/perfetto-ci/\$${x}; done"

test: static_3p lib/.stamp
	GOOGLE_APPLICATION_CREDENTIALS=test-credentials.json \
		dev_appserver.py app.yaml --dev_appserver_log_level ${LOGLEVEL}

cli:
	GOOGLE_APPLICATION_CREDENTIALS=test-credentials.json \
		python -i -c 'from common_utils import *; from config import *; SCOPES += ["https://www.googleapis.com/auth/firebase.database", "https://www.googleapis.com/auth/userinfo.email", "https://www.googleapis.com/auth/datastore"]'

cleandb:
	for x in jobs_queued cls_queued commits jobs_running jobs cls; do curl -X DELETE https://perfetto-ci.firebaseio.com/ci/$$x.json; done

.PHONY: deploy test static_3p
