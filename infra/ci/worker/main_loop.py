#!/usr/bin/env python2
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
import logging
import os
import socket
import subprocess
import sys
import time

from datetime import datetime, timedelta
from oauth2client.client import GoogleCredentials
from config import *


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


def req(method, uri, body=None, etag=None):
  hdr = {}
  if method == 'GET':
    hdr['X-Firebase-ETag'] = 'true'
  if etag:
    hdr['ETag'] = etag
  resp, res = firestore().request(uri, method=method, headers=hdr, body=body)
  assert_http_200(resp, res)
  return resp, res


def worker_loop():
  uri = '%s/jobs_queued.json' % DB
  resp, content = req('GET', uri)
  etag = resp['etag']
  jobs = json.loads(content)
  if not jobs:
    return

  job_id = sorted(jobs.keys())[0]
  logging.debug('Starting job %s', job_id)


  uri = '%s/jobs/%s.json' % (DB, job_id)
  resp, content = req('GET', uri)
  job = json.loads(content)

  uri = '%s/jobs_queued/%s.json' % (DB, job_id)
  resp, content = req('DELETE', uri, etag=etag)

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

  # job_runner.py handles times outs.
  cmd = [os.path.join(os.path.dirname(__file__), 'job_runner.py'), job_id]
  res = subprocess.call(cmd)
  logging.debug('Job runner termintaed with code %s', res)

  uri = '%s/jobs_running/%s.json' % (DB, job_id)
  resp, content = req('DELETE', uri)

  job_patch = {
      'status': 'TIMED_OUT' if res == 2 else 'FAILED' if res else 'COMPLETED',
      'time_ended': datetime.utcnow().isoformat(),
  }
  uri = '%s/jobs/%s.json' % (DB, job_id)
  resp, content = req('PATCH', uri, body=json.dumps(job_patch))


def main():
  logging.basicConfig(
    format='%(asctime)s %(levelname)-8s %(message)s',
    level=logging.DEBUG if os.getenv('VERBOSE') else logging.INFO,
    datefmt='%Y-%m-%d %H:%M:%S')
  while True:
    logging.debug('Starting poll cycle')
    worker_loop()
    time.sleep(5)


if __name__ == '__main__':
  main()
