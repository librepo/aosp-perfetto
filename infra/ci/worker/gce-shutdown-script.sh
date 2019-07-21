#!/bin/bash
set -eux -o pipefail

# Stop only workers, so they mark the job as cancelled and not failed.
docker ps  -q  -f 'name=worker-\d+$' | xargs docker stop -t 30
