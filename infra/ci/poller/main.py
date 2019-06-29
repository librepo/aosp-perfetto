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

import logging
import httplib2
import json
import threading
import webapp2

from datetime import datetime, timedelta
from google.appengine.api import app_identity
from google.appengine.api import taskqueue
from google.appengine.api import urlfetch
from google.appengine.api import users
from google.appengine.ext import deferred
from oauth2client.client import GoogleCredentials

from config import *
from stackdriver_metrics import STACKDRIVER_METRICS

gerrit_auth_header = {}
STACKDRIVER_API = 'https://monitoring.googleapis.com/v3/projects/%s' % PROJECT


def create_metrics():
  for name, metric in STACKDRIVER_METRICS.iteritems():
    logging.debug('Creating metric %s', name)
    req('POST', STACKDRIVER_API + '/metricDescriptors', body=metric)


def write_metrics(metric_dict):
  now = datetime.utcnow().isoformat() + 'Z'
  desc = {'timeSeries': []}
  for key, spec in metric_dict.iteritems():
    desc['timeSeries'] += [{
        'metric': {
            'type': STACKDRIVER_METRICS[key]['type'],
            'labels': spec.get('l', {})
        },
        'resource': {'type': 'global'},
        'points': [{
            'interval': {'endTime': now},
            'value': {'int64Value': str(spec['v'])}
        }]}]
  req('POST', STACKDRIVER_API + '/timeSeries', body=desc)


def get_gerrit_auth():
  if gerrit_auth_header:
    return gerrit_auth_header
  body = {'query': {'kind': [{'name': 'GerritAuth'}]}}
  res = req('POST', 'https://datastore.googleapis.com/v1/projects/%s:runQuery' %
            PROJECT, body=body)
  auth = res['batch']['entityResults'][0]['entity']['properties']
  user = auth['user']['stringValue']
  gitcookie = auth['gitcookie']['stringValue']
  return user, gitcookie


tls = threading.local()
def req(method, uri, body=None, req_etag=False, etag=None, gerrit=False):
  hdr = {'Content-Type': 'application/json; charset=UTF-8'}
  tls_key = 'gerrit_conn' if gerrit else 'oauth2_conn'
  if hasattr(tls, tls_key):
    http = getattr(tls, tls_key)
  else:
    http = httplib2.Http()
    setattr(tls, tls_key, http)
    if gerrit:
      http.add_credentials(*get_gerrit_auth())
    else:
      SCOPES = [
          'https://www.googleapis.com/auth/firebase.database',
          'https://www.googleapis.com/auth/userinfo.email',
          'https://www.googleapis.com/auth/datastore',
          'https://www.googleapis.com/auth/monitoring',
          'https://www.googleapis.com/auth/monitoring.write',
      ]
      creds = GoogleCredentials.get_application_default().create_scoped(SCOPES)
      creds.authorize(http)

  if req_etag:
    hdr['X-Firebase-ETag'] = 'true'
  if etag:
    hdr['if-match'] = etag
  body = json.dumps(body)
  resp, res = http.request(uri, method=method, headers=hdr, body=body)
  if resp.status == 200:
    res = res[4:] if gerrit else res
    return (json.loads(res), resp['etag']) if req_etag else json.loads(res)
  else:
    delattr(tls, tls_key)
    raise Exception(resp, res)


def create_jobs(patch_obj, cl, patchset):
  timestamp = datetime.utcnow().strftime('%Y%m%d%H%M%S')
  logging.debug('Creating jobs fos cl %s/%s', cl, patchset)
  for cfg_name, env in JOB_CONFIGS.iteritems():
    job_id = '%s-%s-%s-%s' % (timestamp, cl, patchset, cfg_name)
    patch_obj['jobs/' + job_id] = {
        'cl': cl,
        'ps': patchset,
        'type': cfg_name,
        'env': env,
        'status': 'QUEUED',
        'time_queued': datetime.utcnow().isoformat(),
    }
    patch_obj['jobs_queued/' + job_id] = 0
    patch_obj['cls/%s/%s' % (cl, patchset)]['jobs'][job_id] = 0


def enqueue_cl(change_id, rev_id, cl, patchset):
  resp = req('GET', '%s/cls/%s/%s.json' % (DB, cl, patchset))
  if resp is not None:
    return
  patch_obj = {
      'cls/%s/%s' % (cl, patchset): {
          'change_id': change_id,
          'revision_id': rev_id,
          'status': 'QUEUED',
          'time_queued': datetime.utcnow().isoformat(),
          'jobs': {},
      }}
  create_jobs(patch_obj, cl, patchset)
  req('PATCH', DB + '.json', body=patch_obj)

  # Update the stackdriver metric that will drive the autoscaler.
  queue = req('GET', DB + '/jobs_queued.json?shallow=true')
  write_metrics({'ci_job_queue_len': {'v': len(queue)}})


def parse_iso_time(time_str):
  return datetime.strptime(time_str, '%Y-%m-%dT%H:%M:%S.%f')


def compute_job_metrics(job_id):
  job = req('GET', '%s/jobs/%s.json' % (DB, job_id))
  t_queued = parse_iso_time(job['time_queued'])
  t_started = parse_iso_time(job['time_started'])
  t_ended = parse_iso_time(job['time_ended'])
  write_metrics({
      'ci_job_queue_time': {
          'l': {'job_type': job['type']},
          'v': int((t_started - t_queued).total_seconds()),
      },
      'ci_job_run_time':  {
          'l': {'job_type': job['type']},
          'v': int((t_ended - t_started).total_seconds()),
      }
  })


def update_completed_cls():
  logging.debug('Looking up completed CLs')
  for key, _ in (req('GET', '%s/completed_cls.json' % DB) or {}).iteritems():
    cl, patchset = key.split('-')
    logging.info('Processing completed CL %s/%s' % (cl, patchset))
    cl_obj = req('GET', '%s/cls/%s/%s.json' % (DB, cl, patchset))
    req('DELETE', '%s/completed_cls/%s-%s.json' % (DB, cl, patchset))
    if SKIP_GERRIT_VOTING:
      continue
    msg = ''
    msg += 'Perfetto CI results\n'
    msg += '-------------------\n'
    msg += 'Jobs:\n'
    for job_id, _ in cl_obj['jobs'].iteritems():
      msg += '  https://perfetto-ci.appspost.com/logs/%s\n' % job_id
      compute_job_metrics(job_id)
    body = {
        'labels': {'Code-Review': 1},
        'message': msg
    }
    logging.debug('Posting results for CL %s/%s' % (cl, patchset))
    url = 'https://%s/a/changes/%s/revisions/%s/review' % (
        GERRIT_HOST, cl_obj['change_id'], cl_obj['revision_id'])
    req('POST', url, body=body, gerrit=True)  # DNS


def poll():
  print 'POLL'
  return # DNS
  # deferred.defer(poll,  _countdown=5)
  update_completed_cls()
  date_limit = (datetime.utcnow() - timedelta(days=1)).strftime('%Y-%m-%d')
  url = 'https://%s/a/changes/?o=CURRENT_REVISION&n=200&q=is:open+after:%s+branch:master+project:%s' % (
      GERRIT_HOST, date_limit, GERRIT_PROJECT)
  resp = req('GET', url, gerrit=True)
  for change in resp:
    if 'revisions' not in change:
      continue
    rev_hash = change['revisions'].keys()[0]
    cl = change['_number']
    patchset = change['revisions'][rev_hash]['_number']
    enqueue_cl(change['id'],  rev_hash, cl, patchset)

class StartHandler(webapp2.RequestHandler):
  def get(self):
    print 'STARTING'
    create_metrics()
    # poll()
    task = taskqueue.add(url='/polla')
    taskqueue.Queue(name='poller').add(task)
    self.response.status_int = 200

class PollHandler(webapp2.RequestHandler):
  def post(self):
    # compute_job_metrics('20190628233141-1000515-6-linux-clang-x86_64-debug')
    # return
    poll()
    self.response.status_int = 200
    self.response.write('')


class LogsHandler(webapp2.RequestHandler):
  def get(self, job_id):
    BATCH_SIZE = 500
    last_key = ''
    self.response.status_int = 200
    self.response.headers['Content-Type'] = 'text/plain'
    tail = self.request.get('tail') or self.request.get('n')
    while True:
      uri = '%s/logs/%s.json?orderBy="$key"' % (DB, job_id)
      if tail:
        uri += '&limitToLast=%s' % tail
      else:
        uri += '&limitToFirst=%d&startAt="%s!"' % (BATCH_SIZE, last_key)
      resp = req('GET', uri) or {}
      logging.info('Fetched %d log lines from %s', len(resp), last_key)
      txt = ''
      for key, line in sorted(resp.iteritems()):
        txt += '[%05.1f] %s\n' % (int(key[0:6], 16) / 1000, line)
        last_key = key
      self.response.write(txt)
      if len(resp) == 0 or tail:
        break


class ChangesHandler(webapp2.RequestHandler):
  def get(self):
    url = ('https://android-review.googlesource.com/changes/?' +
           self.request.query_string)
    result = urlfetch.fetch(url)
    self.response.status_int = result.status_code
    self.response.write(result.content)


app = webapp2.WSGIApplication([
    ('/_ah/start', StartHandler),
    ('/poll', PollHandler),
    ('/changes/', ChangesHandler),
    ('/logs/([a-zA-Z0-9-_]+)', LogsHandler),
], debug=True)
