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
from oauth2client.client import GoogleCredentials

from config import *
from stackdriver_metrics import STACKDRIVER_METRICS

tls = threading.local()
STACKDRIVER_API = 'https://monitoring.googleapis.com/v3/projects/%s' % PROJECT


def parse_iso_time(time_str):
  return datetime.strptime(time_str, '%Y-%m-%dT%H:%M:%S.%f')


def create_stackdriver_metric_definitions():
  logging.info('Creating Stackdriver metric definitions')
  for name, metric in STACKDRIVER_METRICS.iteritems():
    logging.info('Creating metric %s', name)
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
  try:
    req('POST', STACKDRIVER_API + '/timeSeries', body=desc)
  except Exception as e:
    # Metric updates can easily fail due to API throttling. Don't propagate the
    # exception up, only log it.
    logging.error('Metrics update failed: %s', e)


def get_gerrit_credentials():
  '''Retrieve the credentials used to authenticate Gerrit requests

  Returns a tuple (user, gitcookie). These fields are obtained from the Gerrit
  'New HTTP password' page which generates a .gitcookie file and stored in the
  project datastore.
  user: typically looks like git-user.gmail.com.
  gitcookie: is the password after the = token.
  '''
  body = {'query': {'kind': [{'name': 'GerritAuth'}]}}
  res = req('POST', 'https://datastore.googleapis.com/v1/projects/%s:runQuery' %
            PROJECT, body=body)
  auth = res['batch']['entityResults'][0]['entity']['properties']
  user = auth['user']['stringValue']
  gitcookie = auth['gitcookie']['stringValue']
  return user, gitcookie


def req(method, uri, body=None, req_etag=False, etag=None, gerrit=False):
  '''Helper function to handle authenticated HTTP requests.

  Cloud API and Gerrit require two different types of authentication and as
  such need to be handled differently. The HTTP connection is cached in the
  TLS slot to avoid refreshing oauth tokens too often for back-to-back requests.
  Appengine takes care of clearing the TLS slot upon each frontend request so
  these connections won't be recycled for too long.
  '''
  hdr = {'Content-Type': 'application/json; charset=UTF-8'}
  tls_key = 'gerrit_conn' if gerrit else 'oauth2_conn'
  if hasattr(tls, tls_key):
    http = getattr(tls, tls_key)
  else:
    http = httplib2.Http()
    setattr(tls, tls_key, http)
    if gerrit:
      http.add_credentials(*get_gerrit_credentials())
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
    res = res[4:] if gerrit else res  # Strip Gerrit XSSI projection chars.
    return (json.loads(res), resp['etag']) if req_etag else json.loads(res)
  else:
    delattr(tls, tls_key)
    raise Exception(resp, res)


def create_jobs(patch_obj, cl, patchset, git_ref):
  '''Creates the worker jobs (defined in config.py) for the given CL.

  Jobs are keyed by timestamp-cl-patchset-config to get a fair schedule (workers
  pull jobs ordered by the key above).
  It dosn't directly write into the DB, it just appends keys to the passed
  |patch_obj|, so the whole set of CL descriptor + jobs can be added atomically
  to the datastore.
  '''
  logging.info('Creating jobs fos cl %s/%s', cl, patchset)
  timestamp = datetime.utcnow().strftime('%Y%m%d%H%M%S')
  for cfg_name, env in JOB_CONFIGS.iteritems():
    job_id = '%s-%s-%s-%s' % (timestamp, cl, patchset, cfg_name)
    patch_obj['jobs/' + job_id] = {
        'cl': cl,
        'ps': patchset,
        'type': cfg_name,
        'env': dict(env, PERFETTO_TEST_GIT_REF=git_ref),
        'status': 'QUEUED',
        'time_queued': datetime.utcnow().isoformat(),
    }
    patch_obj['jobs_queued/' + job_id] = 0
    patch_obj['cls/%s/%s' % (cl, patchset)]['jobs'][job_id] = 0


def update_queue_len_metric():
  # Update the stackdriver metric that will drive the autoscaler.
  queue = req('GET', DB + '/jobs_queued.json?shallow=true') or {}
  write_metrics({'ci_job_queue_len': {'v': len(queue)}})

def maybe_enqueue_cl(change_id, rev_id, cl, patchset, ref):
  '''Creates the CL + jobs entries in the DB for the given CL if not existing'''
  cl_obj = req('GET', '%s/cls/%s.json' % (DB, cl)) or {}
  if str(patchset) in cl_obj:
    return

  patch_obj = {
      'cls/%s/%s' % (cl, patchset): {
          'change_id': change_id,
          'revision_id': rev_id,
          'status': 'QUEUED',
          'time_queued': datetime.utcnow().isoformat(),
          'jobs': {},
      }}
  create_jobs(patch_obj, cl, patchset, ref)

  # Dequeue jobs for previous patchsets, if any.
  for old_ps, old_ps_obj in cl_obj.iteritems():
    for job_id, job_completed in old_ps_obj['jobs'].iteritems():
      if not job_completed:
        # This is racy (workers can complete the queued jobs while we mark them
        # as cancelled). But it's so rare to not be worth an etag transaction.
        logging.info('Cancelling job for previous patchset %s', job_id)
        patch_obj['cls/%s/%s/status' % (cl, old_ps)] = 'CANCELLED'
        patch_obj['jobs_queued/%s' % job_id] = {}  # {} deletes the entry.
        patch_obj['jobs/%s/status' % job_id] = 'CANCELLED'

  logging.info('Enqueueing jobs for %s/%s', cl, patchset)
  req('PATCH', DB + '.json', body=patch_obj)

  # Update the stackdriver metric that will drive the autoscaler.
  update_queue_len_metric()


def update_job_metrics(job_id):
  logging.info('Updating stackdriver metrics for job %s', job_id)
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
  logging.info('Looking up completed CLs')
  for key, _ in (req('GET', '%s/completed_cls.json' % DB) or {}).iteritems():
    cl, patchset = key.split('-')
    logging.info('Processing completed CL %s/%s' % (cl, patchset))
    cl_obj = req('GET', '%s/cls/%s/%s.json' % (DB, cl, patchset))
    req('DELETE', '%s/completed_cls/%s-%s.json' % (DB, cl, patchset))
    msg = ''
    msg += 'Perfetto CI results\n'
    msg += '-------------------\n'
    msg += 'Jobs:\n'
    for job_id, _ in cl_obj['jobs'].iteritems():
      msg += '  https://perfetto-ci.appspost.com/logs/%s\n' % job_id
      update_job_metrics(job_id)
    body = {
        'labels': {'Code-Review': 1},
        'message': msg
    }
    if SKIP_GERRIT_VOTING:
      logging.info('Skipping Voting on CL %s/%s' % (cl, patchset))
      continue
    logging.info('Posting results for CL %s/%s' % (cl, patchset))
    url = 'https://%s/a/changes/%s/revisions/%s/review' % (
        GERRIT_HOST, cl_obj['change_id'], cl_obj['revision_id'])
    req('POST', url, body=body, gerrit=True)  # DNS


def poll(enqueue_next_only=False):
  taskqueue.add(url='/poll', queue_name='poller', countdown=GERRIT_POLL_SEC)
  if enqueue_next_only:
    return

  # Check if any pending CL has complete (all jobs are done) and update the vote
  # on the Gerrit CL.
  update_completed_cls()

  # Poll for new CLs and enqueue jobs for them.
  date_limit = (datetime.utcnow() - timedelta(days=1)).strftime('%Y-%m-%d')
  url = 'https://%s/a/changes/?o=CURRENT_REVISION&n=200&q=is:open+after:%s+branch:master+project:%s' % (
      GERRIT_HOST, date_limit, GERRIT_PROJECT)
  resp = req('GET', url, gerrit=True)
  for change in resp:
    if 'revisions' not in change:
      continue
    change_id = change['id']
    cl = change['_number']
    rev_hash = change['revisions'].keys()[0]
    patchset = change['revisions'][rev_hash]['_number']
    git_ref = change['revisions'][rev_hash]['ref']
    maybe_enqueue_cl(change_id, rev_hash, cl, patchset, git_ref)

  update_queue_len_metric()


class StartHandler(webapp2.RequestHandler):
  def get(self):
    poll(enqueue_next_only=True)
    create_stackdriver_metric_definitions()
    self.response.status_int = 200
    self.response.write('')


class PollHandler(webapp2.RequestHandler):
  def post(self):
    poll()
    self.response.status_int = 200
    self.response.write('')
  get = post


# TODO maybe remove this.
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
    self.response.status_int = 200
    self.response.write(req('GET', 'https://%s/a/changes/?%s' % (
        GERRIT_HOST, self.request.query_string)))

app = webapp2.WSGIApplication([
    ('/_ah/start', StartHandler),
    ('/poll', PollHandler),
    ('/changes/', ChangesHandler),
    ('/logs/([a-zA-Z0-9-_]+)', LogsHandler),
], debug=True)
