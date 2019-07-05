#!/bin/bash
set -e

# num-workers is set at VM creation time in the Makefile.
URL='http://metadata.google.internal/computeMetadata/v1/instance/attributes/num-workers'
NUM_WORKERS=$(curl --silent --fail -H'Metadata-Flavor:Google' $URL || echo 1)

# This is used by the sandbox containers, NOT needed by the workers.
# This variable needs to be kept in sync with the one in config.py.
export WORKER_CACHE_DIR=/mnt/disks/shared_worker_cache

# If the VM has a local scratch nvme use that, otherwise fall back on tmpfs.
mkdir -p $WORKER_CACHE_DIR
mount -t tmpfs tmpfs $WORKER_CACHE_DIR -o mode=777

# Pull the latest images from the registry.
docker pull eu.gcr.io/perfetto-ci/worker
docker pull eu.gcr.io/perfetto-ci/sandbox

# Create the restricted bridge for the "sandbox" containers.
# Prevent access to the metadata server and impersonating service accounts.
docker network create sandbox -o com.docker.network.bridge.name=sandbox
sudo iptables -I DOCKER-USER -i sandbox -d 169.254.0.0/16 -j REJECT

# These args will be appended to the docker run invocation for the sandbox.
export SANDBOX_NETWORK_ARGS="--network sandbox --dns 8.8.8.8"

# The worker_main_loop.py script creates one docker sandbox container for
# each job invocation. It needs to talk back to the host docker to do so.
# This implies that the worker container is trusted and should never run code
# from the repo, as opposite to the sandbox container that is isolated.
for i in $(seq $NUM_WORKERS); do
docker run -d \
  -v /var/run/docker.sock:/var/run/docker.sock \
  --env WORKER_CACHE_DIR="$WORKER_CACHE_DIR" \
  --env SANDBOX_NETWORK_ARGS="$SANDBOX_NETWORK_ARGS" \
  --rm --name worker-$i \
  --log-driver gcplogs \
  eu.gcr.io/perfetto-ci/worker
done