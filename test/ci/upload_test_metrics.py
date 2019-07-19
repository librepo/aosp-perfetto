#!/usr/bin/env python
# Copyright (C) 2018 The Android Open Source Project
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

from datetime import datetime
from oauth2client.client import GoogleCredentials

PROJECT = 'perfetto-ci'
DB_ROOT = 'https://%s.firebaseio.com' % PROJECT
DB = DB_ROOT + '/ci'

STACKDRIVER_API = 'https://monitoring.googleapis.com/v3/projects/%s' % PROJECT

STACKDRIVER_METRICS = {
  'ci_perf_test_ingest_time_temp': {
    'name': 'ci_perf_test_ingest_time_temp',
    'displayName': 'ci_perf_test_ingest_time_temp',
    'description': 'Ingestion time of perf tests',
    'type': 'custom.googleapis.com/perfetto-ci/ci_perf_test_ingest_time_temp',
    'metricKind': 'GAUGE',
    'valueType': 'INT64',
    'unit': 'ns',
    'metadata': {'samplePeriod': {'seconds': 1}},
    'labels': [{'key': 'test_name', 'valueType': 'STRING'}]
  },
  'ci_perf_test_real_time_temp': {
    'name': 'ci_perf_test_real_time_temp',
    'displayName': 'ci_perf_test_real_time_temp',
    'description': 'Running time of perf tests',
    'type': 'custom.googleapis.com/perfetto-ci/ci_perf_test_real_time_temp',
    'metricKind': 'GAUGE',
    'valueType': 'INT64',
    'unit': 'ns',
    'metadata': {'samplePeriod': {'seconds': 1}},
    'labels': [{'key': 'test_name', 'valueType': 'STRING'}]
  },
}

LOCAL_METRIC_TO_STACKDRIVER = {
  'ingest_time': 'ci_perf_test_ingest_time_temp',
  'real_time': 'ci_perf_test_real_time_temp'
}

class ConcurrentModificationError(Exception):
  pass

def utc_now_iso(utcnow=None):
  return (utcnow or datetime.utcnow()).strftime(r'%Y-%m-%dT%H:%M:%SZ')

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

def extract_metric(test, metric_name):
  data = {
    'test_name': test['name'],
    'metric_name': metric_name,
  }
  test_hash = sha1(data)
  data['value'] = test[metric_name]
  return test_hash, data

def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('metrics_file', type=str,
                      help='File containing the metrics to upload in Google'
                      'Benchmark JSON format')
  args = parser.parse_args()

  with open(args.metrics_file, 'r') as metrics_file:
    raw_metrics = json.loads(metrics_file.read())

  metrics = {}
  for test in raw_metrics['benchmarks']:
    ingest_hash, ingest_metric = extract_metric(test, 'ingest_time')
    metrics[ingest_hash] = ingest_metric

    runtime_hash, runtime_metric = extract_metric(test, 'real_time')
    metrics[runtime_hash] = runtime_metric

  for name, metric in STACKDRIVER_METRICS.iteritems():
    logging.info('Creating metric %s', name)
    req('POST', STACKDRIVER_API + '/metricDescriptors', body=metric)

  # TODO(lalitm): use the job run time rather than this time.
  now = utc_now_iso()
  desc = {'timeSeries': []}
  for _, metric in metrics.iteritems():
    stackdriver_metric_name = LOCAL_METRIC_TO_STACKDRIVER[metric['metric_name']]
    desc['timeSeries'] += [{
        'metric': {
            'type': STACKDRIVER_METRICS[stackdriver_metric_name]['type'],
            'labels': {'test_name': metric['test_name']},
        },
        'resource': {'type': 'global'},
        'points': [{
            'interval': {'endTime': now},
            'value': {'int64Value': str(metric['value'])}
        }]}]
  print(desc)

  try:
    req('POST', STACKDRIVER_API + '/timeSeries', body=desc)
  except Exception as e:
    # Metric updates can easily fail due to Stackdriver API limitations.
    msg = str(e)
    if 'written more frequently than the maximum sampling' not in msg:
      logging.error('Metrics update failed: %s', msg)

  # src = 'perf/%s' % ('test')
  # patch_obj = {}
  # patch_obj[src] = metrics
  # req('PATCH', DB + '.json', body=patch_obj)
  # print(json.dumps(metrics, indent=2))

  return 0

if __name__ == '__main__':
  sys.exit(main())
