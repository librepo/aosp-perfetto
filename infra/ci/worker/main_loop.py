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
import random
import signal
import socket
import subprocess
import sys
import threading
import time

from datetime import datetime, timedelta
from oauth2client.client import GoogleCredentials
from config import DB


class ConcurrentModification(Exception):
  pass


def now_iso(): return datetime.utcnow().isoformat()


def req(method, uri, body=None, req_etag=False, etag=None):
  http = httplib2.Http()
  # SCOPES = [
  #     'https://www.googleapis.com/auth/firebase.database',
  #     'https://www.googleapis.com/auth/userinfo.email']
  # creds = GoogleCredentials.get_application_default().create_scoped(SCOPES)
  # creds.authorize(http)

  hdr = {}
  if req_etag:
    hdr['X-Firebase-ETag'] = 'true'
  if etag:
    hdr['if-match'] = etag
  resp, res = http.request(uri, method=method, headers=hdr, body=body)
  if resp.status == 200:
    return (json.loads(res), resp['etag']) if req_etag else json.loads(res)
  elif resp.status == 412:
    raise ConcurrentModification()
  else:
    raise Exception(resp, res)


def try_acquire_job(job_id):
  ''' Tries to atomically acquire the given job.

  Returns the job JSON object if it managed to acquire and put it into the
  STARTED state, None if another worker got there first.
  '''
  logging.debug('Trying to acquire job %s', job_id)

  uri = '%s/jobs/%s.json' % (DB, job_id)
  job, etag = req('GET', uri, req_etag=True)
  if job['status'] != 'QUEUED':
    return None  # Somebody else took it
  try:
    job['status'] = 'STARTED'
    job['time_started'] = now_iso()
    job['bot'] = socket.gethostname()
    req('PUT', uri, body=json.dumps(job), etag=etag)
    return job
  except ConcurrentModification:
    return None


def worker_loop():
  ''' Pulls a job from the queue and runs it invoking job_runner.py  '''
  uri = '%s/jobs_queued.json?orderBy="$key"&limitToLast=10' % DB
  jobs = req('GET', uri)
  if not jobs:
    return

  # Transactionally acquire a job. Deal with races (two workers trying to
  # acquire the same job).
  job = None
  for job_id in sorted(jobs.keys(), reverse=True):
    job = try_acquire_job(job_id)
    if job is not None:
      break
    logging.info('Raced while trying to acquire job %s, retrying', job_id)
    time.sleep(int(random.random() * 3))
  if job is None:
    logging.error('Failed to acquire a job')
    return

  logging.info('Starting job %s', job_id)

  req('DELETE', '%s/jobs_queued/%s.json' % (DB, job_id))
  req('PUT', '%s/jobs_running/%s.json' % (DB, job_id), body='1')

  cmd = [os.path.join(os.path.dirname(__file__), 'job_runner.py'), job_id]
  proc = subprocess.Popen(cmd, env=dict(os.environ, **job['env']))

  abort = threading.Event()

  def sig_handler(sig, __):
    logging.warn('Received signal %d, aborting', sig)
    abort.set()
    proc.terminate()
  signal.signal(signal.SIGTERM, sig_handler)

  # Timeout is handled by job_runner.py.
  res = None
  while res is None:
    time.sleep(0.1)
    res = proc.poll()

  status = 'TIMED_OUT' if res == 2 else 'FAILED' if res else 'COMPLETED'
  logging.info('Job %s %s with code %s', job_id, status, res)
  req('DELETE', '%s/jobs_running/%s.json' % (DB, job_id))

  if abort.is_set():
    sys.exit(2)

  job_patch = {'status': status, 'time_ended': now_iso()}
  uri = '%s/jobs/%s.json' % (DB, job_id)
  req('PATCH', uri, body=json.dumps(job_patch))

  # Update the CL status. The CL object looks like this:
  # cls/1234/56/jobs:
  #  job_id_1 : 1
  #  job_id_2 : 0
  #  ...
  #  job_id_N : 0
  #
  # This needs to be transactional because multiple workers can finish
  # concurrently and update the same CL. Each of them will set a different
  # key in the "jobs" map, but we need to know which one arrived last.
  success = False
  for i in xrange(10):
    try:
      uri = '%s/cls/%s/%s/jobs.json' % (DB, job['cl'], job['ps'])
      cl_jobs, etag = req('GET', uri, req_etag=True)
      cl_jobs[job_id] = 1
      req('PUT', uri, body=json.dumps(cl_jobs), etag=etag)
      success = True
      break
    except ConcurrentModification:
      time.sleep(0.25 * i)
      continue
  if not success:
    logging.error('Failed to atomically update %s', uri)

  # If this was the last pending job for the CL update its status.
  if all(cl_jobs.values()):
    logging.info('All jobs completed for CL %s/%s', job['cl'], job['ps'])

    uri = '%s/cls/%s/%s.json' % (DB, job['cl'], job['ps'])
    patch_obj = {
        'status': 'COMPLETED',
        'time_ended': now_iso(),
    }
    req('PATCH', uri, body=json.dumps(patch_obj))

    # Append an entry to /completed_cls. The AppEngine looper will update the
    # Gerrit CL.
    uri = '%s/completed_cls/%s-%s.json' % (DB, job['cl'], job['ps'])
    req('PUT', uri, body='1')


def main():
  logging.basicConfig(
      format='%(asctime)s %(levelname)-8s %(message)s',
      level=logging.DEBUG if os.getenv('VERBOSE') else logging.INFO,
      datefmt='%Y-%m-%d %H:%M:%S')
  while True:
    logging.debug('Starting poll cycle')
    try:
      worker_loop()
    except:
      logging.error('Exception in worker loop', exc_info=True)
    time.sleep(5)


if __name__ == '__main__':
  main()
