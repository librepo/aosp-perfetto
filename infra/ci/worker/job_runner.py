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
import json
import os
import Queue
import signal
import socket
import subprocess
import sys
import traceback
import threading
import time

from datetime import datetime, timedelta
from oauth2client.client import GoogleCredentials
from config import DB, DOCKER_IMG
from common_utils import req, ConcurrentModification

''' Runs the given job in an isolated docker container and streams stdout/err
    onto the firebase realtime DB
'''

# SCOPES.append('https://www.googleapis.com/auth/firebase.database')
# SCOPES.append('https://www.googleapis.com/auth/userinfo.email')


def read_nonblock(fd):
  fcntl.fcntl(fd, fcntl.F_SETFL, fcntl.fcntl(fd, fcntl.F_GETFL) | os.O_NONBLOCK)
  res = ''
  while True:
    try:
      buf = os.read(fd.fileno(), 1024)
      if not buf:
        break
      res += buf
    except OSError:
      break
  return res


def log_thread(job_id, queue):
  ''' Uploads stdout/stderr from the queue to the firebase DB.

  Each line is logged as an invidivual entry in the DB, as follows:
  AAAAAABCCCC log line
  where:
  AAAAAA: hex-encodeed timestamp
  B:      'o' if stdout, 'e' if stderr
  CCCCC:  monotonic counter

  This is to allow in-order fetch of logs using a global sorting key.
  '''
  while True:
    batch = queue.get()
    if batch is None:
      break  # EOF
    uri = '%s/logs/%s.json' % (DB, job_id)
    req('PATCH', uri, body=batch)
  logging.debug('Uploader thread terminated')


def main(argv):
  logging.basicConfig(
      format='%(asctime)s %(levelname)-8s %(message)s',
      level=logging.DEBUG if os.getenv('VERBOSE') else logging.INFO,
      datefmt='%Y-%m-%d %H:%M:%S')

  if len(argv) != 2:
    print 'Usage: %s job_id' % argv[0]
    return 1

  job_id = argv[1]
  res = 42

  hostname = '%s-jobrunner' % socket.gethostname()

  # SYS_PTRACE is required for gtest death tests.
  cmd = ['sudo', 'docker', 'run', '--name', job_id, '--cap-add', 'SYS_PTRACE',
         '--tmpfs', '/ramdisk:exec', '--hostname', hostname, '-i', '--rm']
  for kv in [kv for kv in os.environ.items() if kv[0].startswith('PERFETTO_')]:
    cmd += ['--env', '%s=%s' %   kv]
  if os.getenv('WORKER_CACHE_DIR'):
    cmd += ['--volume=%s:/cache' % os.getenv('WORKER_CACHE_DIR')]
  cmd += [DOCKER_IMG]

  q = Queue.Queue()

  # Conversely to real programs, signal handlers in python aren't really async
  # but are queued on the main thread. Hence We need to keep the main thread
  # responsive to react to signals. This is to handle timeouts and graceful
  # termination of the worker container, which dispatches a SIGTERM on stop.
  def sig_handler(sig, _):
    logging.warn('job_runner got signal %s, terminating job %s', sig, job_id)
    subprocess.call(['sudo', 'docker', 'rm', '-f', job_id])
    os._exit(1)  # sys.exit throws a SystemExit exception, _exit really exits.
  signal.signal(signal.SIGTERM, sig_handler)

  log_thd = threading.Thread(target=log_thread, args=(job_id, q))
  log_thd.start()
  devnull = open(os.devnull)
  logging.info('Starting %s', ' '.join(cmd))
  proc = subprocess.Popen(cmd,
                          stdin=devnull,
                          stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,
                          bufsize=65536)
  stdout = ''
  stderr = ''
  tstart = time.time()
  while True:
    ms_elapseed = int((time.time() - tstart) * 1000)
    stdout += read_nonblock(proc.stdout)
    stderr += read_nonblock(proc.stderr)

    # stdout/err pipes are not atomic w.r.t. '\n'. Extract whole lines out into
    # |olines| and keep the last partial line (-1) in the |stdout| buffer.
    olines = stdout.split('\n')
    stdout = olines[-1]
    olines = olines[:-1]

    elines = stderr.split('\n')
    stderr = elines[-1]
    elines = elines[:-1]

    # Each line has a key of the form <time-from-start><out|err><counter>
    # |counter| is relative to the batch and is only used to disambiguate lines
    # fetched at the same time, preserving the ordering.
    lines = zip('o' * len(olines), olines) + zip('e' * len(elines), elines)
    batch = {}
    for counter, (ch, line) in enumerate(lines):
      batch['%06x%s%04x' % (ms_elapseed, ch, counter)] = line
    if batch:
      q.put(batch)
    if proc.poll() is not None:
      res = proc.returncode
      logging.info('Job subprocess terminated with code %s', res)
      break

    # Large sleeps favour batching in the log uploader.
    # Small sleeps favour responsiveness of the signal handler.
    time.sleep(0.25)

  q.put(None)  # EOF maker
  log_thd.join()
  return res


if __name__ == '__main__':
  sys.exit(main(sys.argv))
