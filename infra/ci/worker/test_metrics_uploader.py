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
import json
import hashlib
import logging
import os
import sys

from config import DB, PROJECT
from common_utils import req, utc_now_iso
from dateutil import parser as du_parser
from oauth2client.client import GoogleCredentials

'''
Uploads the performance metrics of the Perfetto tests to StackDriver and
Firebase.
'''


STACKDRIVER_API = 'https://monitoring.googleapis.com/v3/projects/%s' % PROJECT


def sha1(obj):
  hasher = hashlib.sha1()
  hasher.update(json.dumps(obj, sort_keys=True, separators=(',', ':')))
  return hasher.hexdigest()


def metric_list_to_hash_dict(raw_metrics):
  metrics = {}
  for metric in raw_metrics:
    key = '{}-{}'.format(metric['metric'], sha1(metric['tags']))
    metrics[key] = metric
  return metrics


def write_firebase_metrics(job_id, metrics):
  src = 'perf/%s' % job_id
  patch_obj = {}
  patch_obj[src] = metrics
  req('PATCH', DB + '.json', body=patch_obj)


def create_stackdriver_descriptors(metrics):
  descriptors = {}
  for _, metric in metrics.iteritems():
    # TODO(lalitm): Maybe add an assertion here that this descriptor is
    # consistent with other metrics with the same name.
    metric_name = metric['metric']
    descriptors[metric_name] = {
      'name': metric_name,
      'displayName': metric_name,
      'description': '{} metric'.format(metric_name),
      'type': 'custom.googleapis.com/perfetto-ci/{}'.format(metric_name),
      'metricKind': 'GAUGE',
      'valueType': 'DOUBLE',
      'unit': metric['unit'],
      'metadata': {'samplePeriod': {'seconds': 1}},
      'labels': [
        {'key': label, 'valueType': 'STRING'}
        for label in (metric['tags'].keys() + metric['labels'].keys())
      ]
    }
  return descriptors


def write_stackdriver_descriptors(descriptors):
  for _, descriptor in descriptors.iteritems():
    logging.info('Creating metric descriptor for %s', name)
    req('POST', STACKDRIVER_API + '/metricDescriptors', body=descriptor)


def create_stackdriver_metrics(ts, metrics):
  desc = {'timeSeries': []}
  for _, metric in metrics.iteritems():
    metric_name = metric['metric']
    desc['timeSeries'] += [{
        'metric': {
          'type': 'custom.googleapis.com/perfetto-ci/{}'.format(metric_name),
          'labels': dict(
            list(metric.get('tags', {}).items()) +
            list(metric.get('labels', {}).items())
          ),
        },
        'resource': {'type': 'global'},
        'points': [{
          'interval': {'endTime': ts},
          'value': {'doubleValue': str(metric['value'])}
        }]}]
  return desc


def write_stackdriver_metrics(sd_metrics):
  req('POST', STACKDRIVER_API + '/timeSeries', body=sd_metrics)


def main():
  parser = argparse.ArgumentParser()
  parser.add_argument('--job-id', type=str, required=True,
                      help='The Perfetto CI job ID to tie this upload to')
  parser.add_argument('metrics_file', type=str,
                      help='File containing the metrics to upload')
  args = parser.parse_args()

  with open(args.metrics_file, 'r') as metrics_file:
    raw_metrics = json.loads(metrics_file.read())

  # Perfetto CI job IDs have the form {UTC job timestamp}--{opaque id}. Parse
  # out the timestamp and use it as the timestamp for Stackdriver.
  job_ts = args.job_id.split('--')[0]
  zulu_ts = utc_now_iso(du_parser.parse(job_ts))

  metrics = metric_list_to_hash_dict(raw_metrics['metrics'])
  write_firebase_metrics(args.job_id, metrics)

  # Only upload Stackdriver metrics for post-submit runs.
  if os.getenv('PERFETTO_TEST_GIT_REF') == 'ref/heads/master':
    descriptors = create_stackdriver_descriptors(metrics)
    write_stackdriver_descriptors(descriptors)

    sd_metrics = create_stackdriver_metrics(zulu_ts, metrics)
    write_stackdriver_metrics(sd_metrics)

  return 0


if __name__ == '__main__':
  sys.exit(main())
