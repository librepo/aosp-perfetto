#!/usr/bin/env python3
# Copyright (C) 2021 The Android Open Source Project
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
""" Builds all the revisions in channels.json and deploys them if --upload.

See go/perfetto-ui-autopush for docs on how this works end-to-end.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys

from os.path import dirname
pjoin = os.path.join

BUCKET_NAME = 'ui.perfetto.dev'
CUR_DIR = dirname(os.path.abspath(__file__))
ROOT_DIR = dirname(dirname(CUR_DIR))
MERGED_DIST_DIR = '/tmp/ui_dist'


def check_call(args):
  print(' '.join(args))
  subprocess.check_call(args)


def check_output(args):
  return subprocess.check_output(args).decode().strip()


def version_exists(version):
  url = 'https://commondatastorage.googleapis.com/%s/%s/manifest.json' % (
      BUCKET_NAME, version)
  return 0 == subprocess.call(['curl', '-fLs', '-o', '/dev/null', url])


def build_git_revision(channel, git_ref):
  check_call(['git', 'checkout', '--force', '--no-guess', '--quiet', git_ref])
  git_sha = check_output(['git', 'rev-parse', 'HEAD'])
  print('===================================================================')
  print('Building UI for channel %s @ %s (%s)' % (channel, git_ref, git_sha))
  print('===================================================================')
  version_cmd = ['tools/write_version_header.py', '--stdout']
  version = check_output(version_cmd)
  check_call(['git', 'clean', '-dfx'])
  check_call(['tools/install-build-deps', '--ui'])
  check_call(['ui/build'])
  return version


def build_all_channels(initial_branch, channels):
  channel_map = {}
  for chan in channels:
    channel = chan['name']
    git_ref = chan['rev']
    git_ref = initial_branch if git_ref == 'HEAD' else git_ref
    version = build_git_revision(channel, git_ref)
    # version here is something like "v1.2.3".
    channel_map[channel] = version
    dist_dir = 'ui/out/dist/'
    check_call(['cp', '-an', dist_dir + version, MERGED_DIST_DIR])
    if channel != 'stable':
      continue
    # Copy also the /index.html and /service_worker.*, but only for the stable
    # channel.
    for fname in os.listdir(dist_dir):
      fpath = pjoin(dist_dir, fname)
      if os.path.isfile(fpath):
        check_call(['cp', '-an', fpath, MERGED_DIST_DIR])
  return channel_map


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--upload', action='store_true')
  args = parser.parse_args()

  # Read the releases.json, which maps channel names to git refs, e.g.:
  # {name:'stable', rev:'a0b1c2...0}, {name:'canary', rev:'HEAD'}
  channels = []
  with open(pjoin(CUR_DIR, 'channels.json')) as f:
    channels = json.load(f)['channels']

  shutil.rmtree(MERGED_DIST_DIR, ignore_errors=True)
  os.mkdir(MERGED_DIST_DIR)
  initial_branch = check_output(['git', 'rev-parse', '--abbrev-ref', 'HEAD'])
  try:
    channel_map = build_all_channels(initial_branch, channels)
  finally:
    check_call(
        ['git', 'checkout', '--force', '--no-guess', '--quiet', initial_branch])
    check_call(['git', 'clean', '-dfx'])

  print('Updating index in ' + MERGED_DIST_DIR)
  with open(MERGED_DIST_DIR + '/index.html', 'r+') as f:
    index_html = f.read()
    f.seek(0, 0)
    f.truncate()
    index_html = re.sub(r"data-perfetto_version='[^']*'",
                        "data-perfetto_version='%s'" % json.dumps(channel_map),
                        index_html)
    f.write(index_html)

  if not args.upload:
    return

  print('===================================================================')
  print('Uploading to gs://%s' % BUCKET_NAME)
  print('===================================================================')
  cp_cmd = [
      'gsutil', '-m', '-h', 'Cache-Control:public, max-age=3600', 'cp', '-j',
      'html,js,css,wasm'
  ]
  for name in os.listdir(MERGED_DIST_DIR):
    path = pjoin(MERGED_DIST_DIR, name)
    if os.path.isdir(path):
      if version_exists(name):
        print('Skipping upload of %s because it already exists on GCS' % name)
        continue
      check_call(cp_cmd + ['-r', path, 'gs://%s/' % BUCKET_NAME])
    else:
      # /index.html or /service_worker.js{,.map}
      check_call(cp_cmd + [path, 'gs://%s/%s' % (BUCKET_NAME, name)])


if __name__ == '__main__':
  sys.exit(main())
