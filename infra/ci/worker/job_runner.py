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

import fcntl
import logging
import httplib2
import json
import os
import Queue
import signal
import subprocess
import sys
import traceback
import threading
import time

from datetime import datetime, timedelta
from oauth2client.client import GoogleCredentials
from config import DB, JOB_TIMEOUT_SEC, DOCKER_IMG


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
  fcntl.fcntl(fd, fcntl.F_SETFL, fcntl.fcntl(fd, fcntl.F_GETFL) | os.O_NONBLOCK)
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


def log_thread(job_id, queue, abort):
  ''' Uploads stdout/stderr from the queue to the firestore DB.

  Each line is logged as an invidivual entry in the DB, as follows:
  AAAAAABCCCC log line
  where:
  AAAAAA: hex-encodeed timestamp
  B:      'o' if stdout, 'e' if stderr
  CCCCC:  monotonic counter

  This is to allow in-order fetch of logs using a global sorting key.
  '''
  http = firestore()
  headers = {'Connection': 'keep-alive'}
  while not abort.is_set():
    try:
      batch = queue.get(timeout=0.1)
    except Queue.Empty:
      continue
    if batch is None:
      break
    uri = '%s/logs/%s.json' % (DB, job_id)
    logging.debug('Uploading batch of %d lines', len(batch))
    assert_http_200(*http.request(uri, method='PATCH',
                                  headers=headers, body=json.dumps(batch)))
  logging.debug('Uploader thread terminated')


def main(argv):
  logging.basicConfig(
      format='%(asctime)s %(levelname)-8s %(message)s',
      level=logging.DEBUG if os.getenv('VERBOSE') else logging.INFO,
      datefmt='%Y-%m-%d %H:%M:%S')

  if len(argv) != 3:
    print 'Usage: %s job_id env_file' % argv[0]
    return 1

  job_id = argv[1]
  env_file = argv[2]
  res = ''
  # cmd = ['/bin/bash', '-c', 'while true; do date; sleep 0.01; done']
  cmd = ['docker', 'run', '-i', '--name', job_id, '--env-file', env_file,
         '--cap-add=SYS_PTRACE', '--rm', DOCKER_IMG]

  q = Queue.Queue()
  abort = threading.Event()

  def sig_handler(sig, __):
    abort.set()
    subprocess.call(['docker', 'rm', '-f', job_id])
    sys.exit(2 if sig == signal.SIGALRM else 1)

  signal.signal(signal.SIGINT, sig_handler)
  signal.signal(signal.SIGALRM, sig_handler)
  signal.alarm(JOB_TIMEOUT_SEC)
  log_thd = threading.Thread(target=log_thread, args=(job_id, q, abort))
  log_thd.start()
  devnull = open(os.devnull)
  logging.debug('Starting %s', ' '.join(cmd))
  proc = subprocess.Popen(cmd,
                          stdin=devnull,
                          stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,
                          bufsize=65536)
  stdout = ''
  stderr = ''
  tstart = time.time()
  while not abort.is_set():
    now = time.time()
    ms_elapseed = int((now - tstart) * 1000)
    i = 0
    stdout += read_nonblock(proc.stdout)
    stderr += read_nonblock(proc.stderr)

    olines = stdout.split('\n')
    stdout = olines[-1]
    olines = olines[:-1]

    elines = stderr.split('\n')
    stderr = elines[-1]
    elines = elines[:-1]

    lines = zip('o' * len(olines), olines) + zip('e' * len(elines), elines)
    batch = {}
    for ch, line in lines:
      i += 1
      batch['%06x%s%04x' % (ms_elapseed, ch, i)] = line
    if batch:
      q.put(batch)
    if proc.poll() is not None:
      res = proc.returncode
      logging.debug('Subprocess terminated with code %s', res)
      break
    time.sleep(0.25)  # Large sleeps favours batching in the HTTP logger.

  q.put(None)  # EOF maker
  log_thd.join()
  return res


if __name__ == '__main__':
  sys.exit(main(sys.argv))
