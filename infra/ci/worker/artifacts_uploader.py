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
import logging
import mmap
import os
import sys
import subprocess
import time
import threading

from oauth2client.client import GoogleCredentials
from multiprocessing.pool import ThreadPool
from common_utils import init_logging

tls = threading.local()


def get_http_obj():
  http = getattr(tls, 'http', None)
  if http is not None:
    return http
  tls.http = httplib2.Http()
  scopes = ['https://www.googleapis.com/auth/cloud-platform']
  creds = GoogleCredentials.get_application_default().create_scoped(scopes)
  creds.authorize(tls.http)
  return tls.http


def upload_one_file(fpath):
  http = get_http_obj()
  relpath = os.path.relpath(fpath, os.getenv('ARTIFACTS_DIR'))
  ext = os.path.splitext(fpath)[1]
  logging.debug('Uploading %s', relpath)
  fsize = os.path.getsize(fpath)
  mm = ''
  MIMES = {'.html': 'text/html',
           '.js': 'application/javascript',
           '.wasm': 'application/wasm'}
  hdr = {
      'Connection': 'Keep-Alive',
      'Content-Length': fsize,
      'Content-type': MIMES.get(ext, 'application/octet-stream')
  }
  if fsize > 0:
    with open(fpath, 'rb') as f:
      mm = mmap.mmap(f.fileno(), fsize, access=mmap.ACCESS_READ)
  uri = 'https://perfetto-ci-artifacts.storage.googleapis.com/' + relpath
  resp, _ = http.request(uri, method='PUT', headers=hdr, body=mm)
  if fsize > 0:
    mm.close()
  return fsize if resp.status == 200 else -1


def scandir(path):
  for root, _, files in os.walk(path):
    for fname in files:
      fpath = os.path.join(root, fname)
      if os.path.isfile(fpath):
        yield fpath


def scan_and_uplod_artifacts(remove_after_upload=False):
  root = os.getenv('ARTIFACTS_DIR')
  pool = ThreadPool(processes=32)
  for job_id in (x for x in os.listdir(root) if not x.endswith('.tmp')):
    dirpath = os.path.join(root, job_id)
    if not os.path.isdir(dirpath):
      continue
    logging.debug('Uploading %s', dirpath)
    total_size = 0
    uploads = 0
    failures = 0
    for upl_size in pool.imap_unordered(upload_one_file, scandir(dirpath)):
      uploads += 1 if upl_size >= 0 else 0
      failures += 1 if upl_size < 0 else 0
      total_size += upl_size
    logging.info('Uploaded artifacts for %s: %d files, %s failures, %d KB',
                 job_id, uploads, failures, total_size / 1e3)
    if remove_after_upload:
      subprocess.call(['sudo', 'rm', '-rf', dirpath])


def main():
  init_logging()
  logging.info('Artifacts uploader started')
  while True:
    scan_and_uplod_artifacts(remove_after_upload='--rm' in sys.argv)
    time.sleep(5)


if __name__ == '__main__':
  sys.exit(main())
