#!/usr/bin/env python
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

import argparse
import base64
import json
import hashlib
import httplib2
import logging
import sys
import threading

from dateutil import parser
from oauth2client.client import GoogleCredentials

PROJECT = 'perfetto-ci'
DB_ROOT = 'https://%s.firebaseio.com' % PROJECT
DB = DB_ROOT + '/ci'

STACKDRIVER_API = 'https://monitoring.googleapis.com/v3/projects/%s' % PROJECT

STACKDRIVER_METRICS = {
  'ci_perf_test_ingest_time': {
    'name': 'ci_perf_test_ingest_time',
    'displayName': 'ci_perf_test_ingest_time',
    'description': 'Ingestion time of perf tests',
    'type': 'custom.googleapis.com/perfetto-ci/ci_perf_test_ingest_time',
    'metricKind': 'GAUGE',
    'valueType': 'INT64',
    'unit': 'ns',
    'metadata': {'samplePeriod': {'seconds': 1}},
    'labels': [
      {'key': 'test_name', 'valueType': 'STRING'},
      {'key': 'test_type', 'valueType': 'STRING'},
    ]
  },
  'ci_perf_test_real_time': {
    'name': 'ci_perf_test_real_time',
    'displayName': 'ci_perf_test_real_time',
    'description': 'Run time of perf tests',
    'type': 'custom.googleapis.com/perfetto-ci/ci_perf_test_real_time',
    'metricKind': 'GAUGE',
    'valueType': 'INT64',
    'unit': 'ns',
    'metadata': {'samplePeriod': {'seconds': 1}},
    'labels': [
      {'key': 'test_name', 'valueType': 'STRING'},
      {'key': 'test_type', 'valueType': 'STRING'},
    ]
  },
}

LOCAL_METRIC_TO_STACKDRIVER = {
  'ingest_time': 'ci_perf_test_ingest_time',
  'real_time': 'ci_perf_test_real_time',
}

class ConcurrentModificationError(Exception):
  pass

def req(method, uri, body=None, req_etag=False, etag=None):
  hdr = {'Content-Type': 'application/json; charset=UTF-8'}
  http = httplib2.Http()
  creds = GoogleCredentials.get_application_default().create_scoped([
    'https://www.googleapis.com/auth/firebase.database',
    'https://www.googleapis.com/auth/userinfo.email',
    'https://www.googleapis.com/auth/datastore',
    'https://www.googleapis.com/auth/monitoring',
    'https://www.googleapis.com/auth/monitoring.write',
  ])
  creds.authorize(http)

  if req_etag:
    hdr['X-Firebase-ETag'] = 'true'
  if etag:
    hdr['if-match'] = etag
  body = None if body is None else json.dumps(body)
  logging.debug('%s %s', method, uri)
  resp, res = http.request(uri, method=method, headers=hdr, body=body)
  if resp.status == 200:
    return (json.loads(res), resp['etag']) if req_etag else json.loads(res)
  elif resp.status == 412:
    raise ConcurrentModificationError()
  else:
    raise Exception(resp, res)

def sha1(obj):
  hasher = hashlib.sha1()
  hasher.update(json.dumps(obj, sort_keys=True, separators=(',', ':')))
  return hasher.hexdigest()

def extract_metric(test, test_type, metric_name):
  data = {
    'test_name': test['name'],
    'test_type': test_type,
    'metric_name': metric_name,
  }
  test_hash = sha1(data)
  data['value'] = test[metric_name]
  return test_hash, data

def extract_metrics_from_raw(test_type, raw_metrics):
  metrics = {}
  for test in raw_metrics['benchmarks']:
    if test.get('ingest_time') is not None:
      ingest_hash, ingest_metric = extract_metric(test, test_type, 
                                                  'ingest_time')
      metrics[ingest_hash] = ingest_metric

    runtime_hash, runtime_metric = extract_metric(test, test_type, 'real_time')
    metrics[runtime_hash] = runtime_metric
  return metrics

def write_firebase_metrics(job_id, metrics):
  src = 'perf/%s' % job_id
  patch_obj = {}
  patch_obj[src] = metrics
  req('PATCH', DB + '.json', body=patch_obj)

def write_stackdriver_descriptors():
  for name, metric in STACKDRIVER_METRICS.iteritems():
    logging.info('Creating metric %s', name)
    req('POST', STACKDRIVER_API + '/metricDescriptors', body=metric)

def create_stackdriver_metrics(ts, metrics):
  desc = {'timeSeries': []}
  for _, metric in metrics.iteritems():
    stackdriver_metric_name = LOCAL_METRIC_TO_STACKDRIVER[metric['metric_name']]
    desc['timeSeries'] += [{
        'metric': {
            'type': STACKDRIVER_METRICS[stackdriver_metric_name]['type'],
            'labels': {
              'test_name': metric['test_name'],
              'test_type': args.test_type,
            },
        },
        'resource': {'type': 'global'},
        'points': [{
            'interval': {'endTime': timtse},
            'value': {'int64Value': str(metric['value'])}
        }]}]

def write_stackdriver_metrics(desc):
  req('POST', STACKDRIVER_API + '/timeSeries', body=desc)

def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--test_type', type=str, required=True,
                      help='Type of tests this benchmark file contains '
                      '(valid options: metrics, queries or gtest)')
  parser.add_argument('--job_id', type=str, required=True,
                      help='The Perfetto CI job ID to tie this upload to')
  parser.add_argument('metrics_file', type=str,
                      help='File containing the metrics to upload in Google'
                      'Benchmark JSON format')
  args = parser.parse_args()

  with open(args.metrics_file, 'r') as metrics_file:
    raw_metrics = json.loads(metrics_file.read())

  # Perfetto CI job IDs have the form {UTC job timestamp}--{opaque id}. Parse
  # out the timestamp and use it as the timestamp for stackdriver.
  job_ts = job_id.split('--')[0]
  zulu_ts = parser.parse(job_ts).strftime(r'%Y-%m-%dT%H:%M:%SZ')

  metrics = extract_metrics_from_raw(args.test_type, raw_metrics)
  desc = create_stackdriver_metrics(zulu_ts, metrics)

  write_firebase_metrics(args.job_id, metrics)
  write_stackdriver_descriptors()
  write_stackdriver_metrics(desc)

  return 0

if __name__ == '__main__':
  sys.exit(main())
