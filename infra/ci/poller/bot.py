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

import httplib2
import json
import os
import fcntl
import socket
import subprocess
import time

from datetime import datetime, timedelta
from oauth2client.client import GoogleCredentials

GERRIT_HOST = 'android-review.googlesource.com'
PROJECT = 'platform/external/perfetto'
DB = 'https://perfetto-ci.firebaseio.com/ci'
DOCKER_IMG = 'asia.gcr.io/perfetto-ci/perfetto-ci'
JOB_TIMEOUT_SEC = 5


def assert_http_200(response, content):
  if response.status == 200:
    return
  raise Exception(response, content)


def firestore():
  http = httplib2.Http()
  # SCOPES = [
  #     'https://www.googleapis.com/auth/firebase.database',
  #     'https://www.googleapis.com/auth/userinfo.email']
  # creds = GoogleCredentials.get_application_default().create_scoped(SCOPES)
  # creds.authorize(http)
  return http


def read_nonblock(fd):
  fl = fcntl.fcntl(fd, fcntl.F_GETFL)
  fcntl.fcntl(fd, fcntl.F_SETFL, fl | os.O_NONBLOCK)
  res = ''
  while True:
    try:
      buf = os.read(fd.fileno(), 1024)
      if buf is None:
        break
      res += buf
    except OSError:
      break
  return res


def req(method, uri, body=None, etag=None):
  headers = {}
  if method == 'GET':
    headers['X-Firebase-ETag'] = 'true'
  if etag:
    headers['ETag'] = etag
  resp, content = firestore().request(uri, method=method, headers=headers, body=body)
  assert_http_200(resp, content)
  return resp, content


def run_job(job_id, job):
  args = ['/bin/bash', '-c', 'while true; do date; sleep 1; done']
  # cmd = ['docker', 'run', '-i', '--rm', DOCKER_IMG] + args
  cmd = args

  http = firestore()
  tstart = time.time()
  deadline = tstart + JOB_TIMEOUT_SEC

  with open(os.devnull) as devnull:
    proc = subprocess.Popen(cmd,
                            stdin=devnull,
                            stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE,
                            bufsize=1024 * 64)
  timedout = False
  while True:
    stdout = read_nonblock(proc.stdout).split('\n')
    stderr = read_nonblock(proc.stderr).split('\n')
    now = time.time()
    ms_elapseed = int((now - tstart) * 1000)
    i = 0
    all_lines = zip('o' * len(stdout), stdout) + zip('e' * len(stderr), stderr)
    for ch, line in all_lines:
      if not line: continue
      i += 1
      key = '%06x%s%04x' % (ms_elapseed, ch, i)
      uri = '%s/logs/%s/%s.json' % (DB, job_id, key)
      assert_http_200(*http.request(uri, method='PUT', body=json.dumps(line)))
    res = proc.poll()
    if res is not None:
      break
    if now > deadline:
      proc.kill()
      timedout = True
      break
    time.sleep(1)
  print 'DONE'


def worker():
  uri = '%s/jobs_queued.json' % DB
  print uri
  resp, content = req('GET', uri)
  etag = resp['etag']
  jobs = json.loads(content)
  if not jobs:
    return

  job_id = sorted(jobs.keys())[0]

  uri = '%s/jobs/%s.json' % (DB, job_id)
  resp, content = req('GET', uri)
  job = json.loads(content)

  # uri = '%s/jobs_queued/%s.json' % (DB, job_id)
  # resp, content = req('DELETE', uri, etag=etag)

  job_id = sorted(jobs.keys())[0]
  uri = '%s/jobs_running/%s.json' % (DB, job_id)
  resp, content = req('PUT', uri, body='1')

  job_patch = {
      'status': 'STARTED',
      'time_started': datetime.utcnow().isoformat(),
      'bot': socket.gethostname()
  }
  uri = '%s/jobs/%s.json' % (DB, job_id)
  resp, content = req('PATCH', uri, body=json.dumps(job_patch))

  run_job(job_id, job)

  uri = '%s/jobs_running/%s.json' % (DB, job_id)
  resp, content = req('DELETE', uri)

  job_patch = {
      'status': 'COMPLETED',
      'time_ended': datetime.utcnow().isoformat(),
  }
  uri = '%s/jobs/%s.json' % (DB, job_id)
  resp, content = req('PATCH', uri, body=json.dumps(job_patch))


def main():
  worker()


if __name__ == '__main__':
  main()
