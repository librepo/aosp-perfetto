#!/usr/bin/env python3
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
''' Worker main loop.

Runs a github action ephemeral runner in a nested  sandboxed docker container.
It also handles graceful container termination.
'''

import logging
import os
import signal
import socket
import subprocess
import threading
import time
import traceback

from config import DB, SANDBOX_IMG, GITHUB_REPO, SANDBOX_SVC_ACCOUNT

from get_github_token import get_github_token

CUR_DIR = os.path.dirname(__file__)

# The container name will be deadb33f-sandbox-N.
SANDBOX_NAME = socket.gethostname().replace('-worker-', '-sandbox-')

sigterm = threading.Event()


def worker_loop():
  # Remove stale jobs, if any.
  subprocess.call(['sudo', 'docker', 'rm', '-f', SANDBOX_NAME])

  # Impersonate the sandbox service account. This creates a temporary downgraded
  # service account that we pass to the sandbox. The sandbox service account
  # is allowed only storage object creation for untrusted CI artifacts.
  # sandbox_svc_token = subprocess.check_output([
  #     'gcloud', 'auth', 'application-default',
  #     'print-access-token'
  #     '--impersonate-service-account=%s' % SANDBOX_SVC_ACCOUNT,
  # ])

  # Run the nested docker container that will execute the ephemeral GitHub
  # action runner in the sandbox image.
  cmd = [
      'sudo', 'docker', 'run', '--rm', '--name', SANDBOX_NAME, '--hostname',
      SANDBOX_NAME, '--cap-add', 'SYS_PTRACE', '--tmpfs', '/tmp:exec'
  ]

  # Obtain the (short-lived) token to register the Github Action Runner and
  # pass it to the sandbox.
  github_token = get_github_token()
  cmd += ['--env', 'GITHUB_TOKEN=%s' % github_token]
  cmd += ['--env', 'GITHUB_REPO=%s' % GITHUB_REPO]
  # cmd += ['--env', 'SANDBOX_SVC_TOKEN=%s' % sandbox_svc_token]

  # Propagate PERFETTO_ environment variables
  for kv in [kv for kv in os.environ.items() if kv[0].startswith('PERFETTO_')]:
    cmd += ['--env', '%s=%s' % kv]

  # We use the tmpfs mount created by gce-startup-script.sh, if present. The
  # problem is that Docker doesn't allow to both override the tmpfs-size and
  # prevent the "-o noexec". In turn the default tmpfs-size depends on the host
  # phisical memory size.
  if os.getenv('SANDBOX_TMP'):
    cmd += ['-v', '%s:/ci/ramdisk' % os.getenv('SANDBOX_TMP')]
  else:
    cmd += ['--tmpfs', '/ci/ramdisk:exec']

  # Rationale for the conditional branches below: when running in the real GCE
  # environment, the gce-startup-script.sh mounts these directories in the right
  # locations, so that they are shared between all workers.
  # When running the worker container outside of GCE (i.e.for local testing) we
  # leave these empty. The VOLUME directive in the dockerfile will cause docker
  # to automatically mount a scratch volume for those.
  # This is so that the CI containers can be tested without having to do the
  # work that gce-startup-script.sh does.
  if os.getenv('SHARED_WORKER_CACHE'):
    cmd += ['--volume=%s:/ci/cache' % os.getenv('SHARED_WORKER_CACHE')]

  artifacts_dir = None
  if os.getenv('ARTIFACTS_DIR'):
    artifacts_dir = os.path.join(os.getenv('ARTIFACTS_DIR'), SANDBOX_NAME)
    subprocess.call(['sudo', 'rm', '-rf', artifacts_dir])
    os.mkdir(artifacts_dir)
    cmd += ['--volume=%s:/ci/artifacts' % artifacts_dir]

  cmd += os.getenv('SANDBOX_NETWORK_ARGS', '').split()
  cmd += [SANDBOX_IMG]

  # This spawns the sandbox that runs one ephemeral GitHub Action job and
  # terminates when done.
  subprocess.call(cmd)

  if artifacts_dir:
    artifacts_uploader = os.path.join(CUR_DIR, 'artifacts_uploader.py')
    cmd = ['setsid', artifacts_uploader, '--dir=' + artifacts_dir, '--rm']
    subprocess.call(cmd)


def sig_handler(_, __):
  logging.warning('Interrupted by signal, exiting worker')
  subprocess.call(['sudo', 'docker', 'kill', SANDBOX_NAME])
  sigterm.set()


def main():
  logging.basicConfig(
      format='%(levelname)-8s %(asctime)s %(message)s',
      level=logging.DEBUG if os.getenv('VERBOSE') else logging.INFO,
      datefmt=r'%Y-%m-%d %H:%M:%S')
  logging.info('Worker started')
  signal.signal(signal.SIGTERM, sig_handler)
  signal.signal(signal.SIGINT, sig_handler)

  while not sigterm.is_set():
    try:
      worker_loop()
    except:
      logging.error('Exception in worker loop:\n%s', traceback.format_exc())
    if sigterm.is_set():
      break
    time.sleep(1)


if __name__ == '__main__':
  main()
