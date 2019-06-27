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

GERRIT_HOST = 'android-review.googlesource.com'
PROJECT = 'platform/external/perfetto'
DB = 'https://perfetto-ci.firebaseio.com/ci'

JOB_CONFIGS = {
  'clang-x86_64-msan': {
    'GN_ARGS': 'is_debug=false is_msan=true',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'clang-x86_64-asan_lsan_ubsan': {
    'GN_ARGS': 'is_debug=false is_ubsan=true is_asan=true is_lsan=true',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'clang-1': {
    'GN_ARGS': 'is_debug=false is_ubsan=true is_asan=true is_lsan=true',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
  'clang-2': {
    'GN_ARGS': 'is_debug=false is_ubsan=true is_asan=true is_lsan=true',
    'ENTRYPOINT': 'infra/kokoro_ci/run_standalone_tests.sh'
  },
}

def assert_http_200(response, content):
  if response.status == 200:
    return
  raise Exception(response, content)


def firestore():
    http = httplib2.Http()
    SCOPES = [
    'https://www.googleapis.com/auth/firebase.database',
    'https://www.googleapis.com/auth/userinfo.email']
    creds = GoogleCredentials.get_application_default().create_scoped(SCOPES)
    # creds.authorize(http)
    return http


def enqueue_jobs(cl, patchset):
  for cfg_name, env in JOB_CONFIGS.iteritems():
    key = datetime.utcnow().strftime('%Y%m%d%H%M%S')
    key += '-%s-%s-%s' % (cl, patchset, cfg_name)
    uri = '%s/jobs/%s.json' % (DB, key)
    spec = {
        'cl': cl,
        'ps': patchset,
        'env': env,
        'status': 'QUEUED',
        'time_queued': datetime.utcnow().isoformat(),
    }
    resp, cnt = firestore().request(uri, method='PUT', body=json.dumps(spec))
    assert_http_200(resp, cnt)

    uri = '%s/jobs_queued/%s.json' % (DB, key)
    resp, cnt = firestore().request(uri, method='PUT', body='1')
    assert_http_200(resp, cnt)


def enqueue_cl(cl, patchset):
  uri = '%s/cls/%s/%s.json' % (DB, cl, patchset)
  resp, content = firestore().request(uri, method='GET')
  assert_http_200(resp, content)
  resp = json.loads(content)
  if resp is None:
    # Create the CL object
    job = {'status': 'QUEUED', 'time_queued': datetime.utcnow().isoformat()}
    resp, content = firestore().request(uri, method='PUT', body=json.dumps(job))
    assert_http_200(resp, content)
    enqueue_jobs(cl, patchset)


class PollHandler(webapp2.RequestHandler):
  def get(self):
    date_limit = (datetime.utcnow() - timedelta(days=1))
    date_limit = date_limit.strftime('%Y-%m-%d')
    url = 'https://%s/changes/?o=CURRENT_REVISION&n=200&q=is:open+after:%s+branch:master+project:%s' % (GERRIT_HOST, date_limit, PROJECT)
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
      enqueue_cl(cl, patchset)
      break
    self.response.write('')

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
