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

import base64
import logging
import webapp2
import json
import httplib2

from google.appengine.api import urlfetch
from datetime import datetime, timedelta
from google.appengine.api import app_identity
from google.appengine.api import users
from oauth2client.client import GoogleCredentials

from config import *

gerrit_auth_header = {}


def assert_http_200(response, content):
  if response.status == 200:
    return
  raise Exception(response, content)


def create_metric():
  desc = {
      'name': 'ci_jobs_queud',
      'displayName': 'ci_jobs_queued',
      'description': 'CI jobs queued',
      'type': 'custom.googleapis.com/perfetto-ci/jobs_queue_length',
      'metricKind': 'GAUGE',
      'valueType': 'INT64',
      'labels': []
  }
  uri = 'https://monitoring.googleapis.com/v3/projects/%s/metricDescriptors' % PROJECT
  print uri
  print req('POST', uri, body=desc)


def write_metric(value):
  desc = {
      'timeSeries': [
          {
              'metric': {
                  'type': 'custom.googleapis.com/perfetto-ci/jobs_queue_length',
              },
              'resource': {
                  'type': 'global',
              },
              'points': [
                  {
                      'interval': {
                          'endTime': datetime.utcnow().isoformat() + 'Z'
                      },
                      'value': {
                          'int64Value': str(value)
                      }
                  }
              ]
          }
      ]
  }
  uri = 'https://monitoring.googleapis.com/v3/projects/%s/timeSeries' % PROJECT
  print uri
  print req('POST', uri, body=desc)



def get_gerrit_auth():
  if gerrit_auth_header:
    return gerrit_auth_header
  body = {'query': {'kind': [{'name': 'GerritAuth'}]}}
  res = req('POST', 'https://datastore.googleapis.com/v1/projects/%s:runQuery' %
            PROJECT, body=body)
  auth = res['batch']['entityResults'][0]['entity']['properties']
  user = auth['user']['stringValue']
  gitcookie = auth['gitcookie']['stringValue']
  token = base64.b64encode('%s:%s' % (user, gitcookie))
  gerrit_auth_header['Authorization'] = 'Basic ' + token
  return gerrit_auth_header


def req(method, uri, body=None, req_etag=False, etag=None, gerrit=False):
  http = httplib2.Http()
  hdr = {'Content-Type': 'application/json; charset=UTF-8'}
  if gerrit:
    hdr.update(get_gerrit_auth())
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
    raise Exception(resp, res)


def create_jobs(patch_obj, cl, patchset):
  timestamp = datetime.utcnow().strftime('%Y%m%d%H%M%S')
  for cfg_name, env in JOB_CONFIGS.iteritems():
    job_id = '%s-%s-%s-%s' % (timestamp, cl, patchset, cfg_name)
    patch_obj['jobs/' + job_id] = {
        'cl': cl,
        'ps': patchset,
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


def update_completed_cls():
  for key, _ in (req('GET', '%s/completed_cls.json' % DB) or {}).iteritems():
    cl, patchset = key.split('-')
    cl_obj = req('GET', '%s/cls/%s/%s.json' % (DB, cl, patchset))
    req('DELETE', '%s/completed_cls/%s-%s.json' % (DB, cl, patchset))
    msg = ''
    msg += 'Perfetto CI results\n'
    msg += '-------------------\n'
    msg += 'Jobs:\n'
    for job_id, _ in cl_obj['jobs'].iteritems():
      msg += '  https://perfetto-ci.appspost.com/logs/%s\n' % job_id
    body = {
        'labels': {'Code-Review': 1},
        'message': msg
    }
    url = 'https://%s/a/changes/%s/revisions/%s/review' % (
        GERRIT_HOST, cl_obj['change_id'], cl_obj['revision_id'])
    req('POST', url, body=body, gerrit=True)


cnt = [0]
class PollHandler(webapp2.RequestHandler):
  def get(self):
    if cnt[0] == 0:
      create_metric()
    cnt[0] += 1
    write_metric(cnt[0])
    return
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
      if str(cl) != '1000515':
        logging.error('Skipping CL, DNS')
        continue  # DNS
      patchset = change['revisions'][rev_hash]['_number']
      enqueue_cl(change['id'],  rev_hash, cl, patchset)
    self.response.status_int = 200
    self.response.write('')

# TODO: Purge finished jobs and setup the autoscaler.


class ChangesHandler(webapp2.RequestHandler):
  def get(self):
    url = ('https://android-review.googlesource.com/changes/?' +
           self.request.query_string)
    result = urlfetch.fetch(url)
    self.response.status_int = result.status_code
    self.response.write(result.content)


app = webapp2.WSGIApplication([
    ('/poll', PollHandler),
    ('/changes/', ChangesHandler),


], debug=True)
