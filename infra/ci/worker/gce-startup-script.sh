#!/bin/bash
set -e

# num-workers is set at VM creation time in the Makefile.
URL='http://metadata.google.internal/computeMetadata/v1/instance/attributes/num-workers'
NUM_WORKERS=$(curl --silent --fail -H'Metadata-Flavor:Google' $URL || echo 1)

# Pull the latest images.
docker pull eu.gcr.io/perfetto-ci/worker
docker pull eu.gcr.io/perfetto-ci/testrunner

for i in $(seq $NUM_WORKERS); do
docker run -d \
  -v /var/run/docker.sock:/var/run/docker.sock \
  --log-driver gcplogs --rm --name worker-$i \
  eu.gcr.io/perfetto-ci/worker
done