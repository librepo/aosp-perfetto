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

import webapp2
import json
import httplib2

from google.appengine.api import urlfetch
from datetime import datetime, timedelta
from google.appengine.api import app_identity
from google.appengine.api import users
from oauth2client.client import GoogleCredentials

from config import *


def assert_http_200(response, content):
  if response.status == 200:
    return
  raise Exception(response, content)


def req(method, uri, body=None, req_etag=False, etag=None):
  http = httplib2.Http()
  # SCOPES = [
  #     'https://www.googleapis.com/auth/firebase.database',
  #     'https://www.googleapis.com/auth/userinfo.email']
  # creds = GoogleCredentials.get_application_default().create_scoped(SCOPES)
  # creds.authorize(http)

  hdr = {}
  if req_etag:
    hdr['X-Firebase-ETag'] = 'true'
  if etag:
    hdr['if-match'] = etag
  resp, res = http.request(uri, method=method, headers=hdr, body=body)
  if resp.status == 200:
    return (json.loads(res), resp['etag']) if req_etag else json.loads(res)
  else:
    raise Exception(resp, res)


def create_jobs(patch_obj, cl, patchset):
  for cfg_name, env in JOB_CONFIGS.iteritems():
    job_id = datetime.utcnow().strftime('%Y%m%d%H%M%S')
    job_id += '-%s-%s-%s' % (cl, patchset, cfg_name)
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
  req('PATCH', DB + '.json', body=json.dumps(patch_obj))


def update_completed_cls():
  for key in req('GET', '%s/completed_cls.json' % DB):
    cl, patchset = key.split('-')
    cl_obj = req('GET', '%s/cls/%s/%s.json' % (DB, cl, patchset))
    body = {
      'labels': { 'Verified': 1},
      'message': 'Perfetto CI: All good'
    }
    url = 'https://%s/changes/%s/revisions/%s/review' % (
        GERRIT_HOST, cl_obj['change_id'], cl_obj['revision_id'])
    http = httplib2.Http()
    resp, content = http.request(url, method='POST', body=body)
    if resp.status != 200:
      logging.error('Failed to update gerrit CL %s/%s: HTTP %s :  %s', cl, patchset, resp.status, resp, content)
      continue
    req('DELETE', '%s/completed_cls/%s-%s.json' % (DB, cl, patchset)):


class PollHandler(webapp2.RequestHandler):
  def get(self):
    update_completed_cls()
    return
    date_limit = (datetime.utcnow() - timedelta(days=1))
    date_limit = date_limit.strftime('%Y-%m-%d')
    url = 'https://%s/changes/?o=CURRENT_REVISION&n=200&q=is:open+after:%s+branch:master+project:%s' % (
        GERRIT_HOST, date_limit, PROJECT)
    result = urlfetch.fetch(url)
    resp = result.content
    if result.status_code != 200:
      raise Exception('Gerrit error %s : %s' % (result.status_code, resp))
    self.response.status_int = 200
    resp = json.loads(resp[5:])
    for change in resp:
      if 'revisions' not in change:
        continue
      rev_hash = change['revisions'].keys()[0]
      cl = change['_number']
      patchset = change['revisions'][rev_hash]['_number']
      enqueue_cl(change['id'],  rev_hash, cl, patchset)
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
