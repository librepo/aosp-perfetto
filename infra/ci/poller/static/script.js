/**
 * Copyright (c) 2017 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License"); you
 * may not use this file except in compliance with the License. You may
 * obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
 * implied. See the License for the specific language governing
 * permissions and limitations under the License.
 */

'use strict';

const REPO_URL = 'https://android.googlesource.com/platform/external/perfetto/';
const GERRIT_REVIEW_URL = 'https://android-review.googlesource.com/c/platform/external/perfetto';
const CHANGES_URL = '/changes/?q=project:platform/external/perfetto+-age:7days+-is:abandoned&o=DETAILED_ACCOUNTS&o=CURRENT_REVISION';
const REPO = 'catapult-project/perfetto';
const DB = 'https://perfetto-ci.firebaseio.com';

const JOB_TYPES = [
  { id: 'linux-gcc7-x86_64-release', label: 'rel' },
  { id: 'linux-clang-x86_64-debug', label: 'dbg' },
  { id: 'linux-clang-x86_64-tsan', label: 'tsan' },
  { id: 'linux-clang-x86_64-msan', label: 'msan' },
  { id: 'linux-clang-x86_64-asan_lsan', label: '{a,l}san' },
  { id: 'linux-clang-x86_64-libfuzzer', label: 'fuzzer' },
  { id: 'ui-clang-x86_64-debug', label: 'dbg' },
  { id: 'ui-clang-x86_64-release', label: 'rel' },
  { id: 'android-clang-arm-release', label: 'rel' },
  { id: 'android-clang-arm-asan', label: 'asan' },
];

// Chart IDs from the Stackdriver daashboard
// https://app.google.stackdriver.com/dashboards/5008687313278081798?project=perfetto-ci.
const STATS_CHART_IDS = [
  '2617092544855936024',
  '4267839446710144510',
  '13112965165933080534',
  '2617092544855936456',
  '13690177744284761489',
  '6055813426334723906',
];

let state = {
  gerritCls: [],  // An array of CL objects retrieved from Gerrit.
  dbCLs: {}, // Maps 'NNNNNN-MM' -> DB CL object.
  // Maps 'jobId' -> DB job object. A jobId looks like this:
  // 20190702143507-1008614-9-android-clang-arm-asan
  dbJobs: {},

  termJobId: undefined,  // The job id currently being shown by the terminal.
  termNeedsClear: false,
  termLines: [
    'Hover a CL icon to see the log tail.',
    'Click on it to load the full log.'
  ],

  // Firebase listeners.
  realTimeLogRef: undefined,
  clRefs: {},
  jobRefs: {}
};

let term = undefined;

function main() {
  firebase.initializeApp({ databaseURL: DB });
  Terminal.applyAddon(fit);
  Terminal.applyAddon(search);

  m.route(document.body, '/cls', {
    '/cls': CLsPageRenderer,
    '/logs/:jobId': LogsPageRenderer,
    '/stats': StatsPageRenderer,
  });

  setInterval(fetchGerritCLs, 15000);
  fetchGerritCLs();
}

// -----------------------------------------------------------------------------
// Rendering functions
// -----------------------------------------------------------------------------

function renderHeader() {
  var act = function(id) {
    return m.route.get().startsWith(`/${id}`) ? '.active' : '';
  };
  return m('header',
    m('h1', 'Perfetto ', m('span', 'CI')),
    m('nav',
      m(`div${act('cls')}`, m('a[href=/#!/cls]', 'CLs')),
      m(`div${act('jobs')}`, m('a[href=/#!/jobs]', 'Jobs')),
      m(`div${act('stats')}`, m('a[href=/#!/stats]', 'Stats')),
      m(`div`, m('a[href=https://goto.google.com/perfetto-ci-logs][target=_blank]', 'Logs')),
      m(`div`, m('a[href=https://docs.perfetto.dev/#/continuous-integration][target=_blank]', 'Docs')),
    )
  );
}

var CLsPageRenderer = {
  view: function () {
    return [
      renderHeader(),
      m('main#cls',
        m('div.table-scrolling-container',
          m('table.cls-table',
            m('thead',
              m('tr',
                m('td[rowspan=4]', 'Subject'),
                m('td[rowspan=4]', 'Status'),
                m('td[rowspan=4]', 'Owner'),
                m('td[rowspan=4]', 'Updated'),
                m('td[colspan=10]', 'Bots'),
              ),
              m('tr',
                m('td[colspan=8]', 'linux'),
                m('td[colspan=2]', 'android'),
              ),
              m('tr',
                m('td', 'gcc7'),
                m('td[colspan=5]', 'clang'),
                m('td[colspan=2]', 'ui'),
                m('td[colspan=2]', 'clang-arm'),
              ),
              m('tr#cls_header',
                JOB_TYPES.map(job => m(`td#${job.id}`, job.label))
              ),
            ),
            m('tbody', state.gerritCls.map(renderCLRow))
          )
        ),
        m('div#term-container', m(TermRenderer))
      )];
  }
};

function renderCLRow(cl) {
  let lastUpdateText = '';
  const lastUpdateMins = Math.ceil((Date.now() - cl.lastUpdate) / 60000);
  if (lastUpdateMins < 60) {
    lastUpdateText = lastUpdateMins + ' mins ago';
  } else if (lastUpdateMins < 60 * 24) {
    lastUpdateText = Math.ceil(lastUpdateMins / 60) + ' hours ago';
  } else {
    lastUpdateText = cl.lastUpdate.toLocaleDateString();
  }

  return m(`tr.${cl.status}`,
    m('td',
      m(`a[href=${GERRIT_REVIEW_URL}/+/${cl.num}/${cl.psNum}]`, cl.subject)
    ),
    m('td', cl.status),
    m('td', cl.owner.replace('@google.com', '@')),
    m('td', lastUpdateText),
    JOB_TYPES.map(x => renderClJobCell(cl.num, cl.psNum, x.id))
  );
}

function renderClJobCell(clNum, psNum, jobType) {
  const clKey = `${clNum}-${psNum}`;
  let jobStatus = 'UNKNOWN';
  let logUrl = '#';
  const eventHandlers = {};


  // To begin with check that the given CL/PS is present in the DB (the
  // AppEngine cron job might have not seen that at all yet).
  // If it is, find the global job id for the given jobType for the passed CL.
  const cl = state.dbCLs[clKey];
  if (cl !== undefined) {
    for (const jobId in cl.jobs) {
      const job = state.dbJobs[jobId];
      if (job !== undefined && job.type == jobType) {
        // We found the job object that corresponds to jobType for the given CL.
        jobStatus = job.status;
        logUrl = `#!/logs/${jobId}`;
        eventHandlers['onmouseover'] = () => showLogTail(jobId);
      }
    }
  }

  const ICON_MAP = {
    'COMPLETED': 'check_circle',
    'STARTED': 'autorenew',
    'QUEUED': 'hourglass_full',
    'FAILED': 'bug_report',
    'TIMED_OUT': 'bug_report',
  };
  const icon = ICON_MAP[jobStatus] || 'not_interested';
  return m('td.job',
    m(`a.${jobStatus}[href=${logUrl}][title=${jobStatus}]`,
      eventHandlers,
      m(`i.material-icons`, icon)
    )
  );
}

var TermRenderer = {
  oncreate: function (vnode) {
    console.log('Creating terminal object');
    term = new Terminal({ rows: 6, fontSize: 12, scrollback: 100000 });
    term.open(vnode.dom);
    term.fit();
  },
  onupdate: function (vnode) {
    if (state.termNeedsClear) {
      term.clear()
    }
    state.termNeedsClear = false;
    for (const line of state.termLines) {
      term.write(line + '\r\n');
    }
    state.termLines = [];
  },
  view: function () {
    return m('#term');
  }
};


var LogsPageRenderer = {
  oncreate: function (vnode) {
    showFullLog(vnode.attrs.jobId);
  },
  view: function () {
    return [
      renderHeader(),
      m('div#term-container', m(TermRenderer))
    ];
  }
}

var StatsPageRenderer = {
  view: function () {

    var makeIframe = id => {
      return m('iframe', {
        src: `https://public.google.stackdriver.com/public/chart/${id}?timeframe=1w&drawMode=color&showLegend=false&theme=light`,
        scrolling: 'no',
        seamless: 'seamless',
      });
    };

    return [
      renderHeader(),
      m('main#stats',
        m('.stats-grid', STATS_CHART_IDS.map(makeIframe))
      )
    ];
  }
}

// -----------------------------------------------------------------------------
// Business logic (handles fetching from Gerrit and Firebase DB).
// -----------------------------------------------------------------------------

// Fetches the list of CLs from gerrit and updates the state.
async function fetchGerritCLs() {
  console.log('Fetching CL list from Gerrit');
  const response = await fetch(CHANGES_URL);
  state.gerritCls = [];
  console.assert(response.status === 200);
  const cls = [];
  for (const e of JSON.parse(await response.text())) {
    const revHash = Object.keys(e.revisions)[0];
    const cl = {
      subject: e.subject,
      status: e.status,
      num: e._number,
      revHash: revHash,
      psNum: e.revisions[revHash]._number,
      lastUpdate: new Date(e.updated + ' UTC'),
      owner: e.owner.email,
    };
    cls.push(cl);
    fetchCIStatusForCl(cl.num, cl.psNum);
  }
  state.gerritCls = cls;
  m.redraw();
}

// Retrieves the status of a given (CL, PS) in the DB.
async function fetchCIStatusForCl(clNum, psNum) {
  const key = `${clNum}-${psNum}`;
  if (key in state.clRefs) return;  // Aslready have a listener for this key.
  const ref = firebase.database().ref(`/ci/cls/${clNum}/${psNum}`);
  state.clRefs[key] = ref;
  ref.on('value', (e) => {
    const cl = e.val();
    if (!cl) return;
    state.dbCLs[key] = cl;
    for (var jobId in cl.jobs) {
      fetchCIStatusForJob(jobId);
    }
    m.redraw();
  });
}

async function fetchCIStatusForJob(jobId) {
  if (jobId in state.jobRefs) return;  // Already have a listener for this key.
  const ref = firebase.database().ref(`/ci/jobs/${jobId}`);
  state.jobRefs[jobId] = ref;
  ref.on('value', (e) => {
    if (e.val()) state.dbJobs[jobId] = e.val();
    m.redraw();
  });
}


async function showLogTail(jobId) {
  if (state.termJobId === jobId) return;  // Already on it.
  const TAIL = 20;
  state.termLines.push(`Fetching last ${TAIL} lines for ${jobId}.`);
  state.termLines.push(`Click on the CI icon to see the full log.\r\n`);
  state.termJobId = jobId;
  m.redraw();
  const ref = firebase.database().ref(`/ci/logs/${jobId}`);
  const lines = (await ref.orderByKey().limitToLast(TAIL).once('value')).val();
  if (state.termJobId !== jobId || !lines) return;
  const lastKey = showLogs(lines);
  startRealTimeLogs(jobId, lastKey);
}

async function showFullLog(jobId) {
  state.termNeedsClear = true;
  state.termLines.push(`Fetching full for ${jobId} ... \r\n`);
  state.termJobId = jobId;
  m.redraw();

  // Suspend any other real-time logging in progress.
  stopRealTimeLogs();

  // Starts a chain of async tasks that fetch the current log lines in batches.
  state.termJobId = jobId;
  const ref = firebase.database().ref(`/ci/logs/${jobId}`).orderByKey();
  let lastKey = '';
  const BATCH = 1000;
  for (; ;) {
    const batchRef = ref.startAt(`${lastKey}!`).limitToFirst(BATCH);
    const logs = (await batchRef.once('value')).val();
    if (!logs)
      break;
    lastKey = drawLogs(logs);
  }

  startRealTimeLogs(jobId, lastKey)
}

function startRealTimeLogs(jobId, lastLineKey) {
  console.log('Starting real-time logs for ', jobId);
  stopRealTimeLogs();
  state.realTimeLogRef = firebase.database().ref(`/ci/logs/${jobId}`).orderByKey().startAt(`${lastLineKey}!`);
  state.realTimeLogRef.on('value', res => {
    const lines = res.val();
    if (state.termJobId !== jobId || !lines) return;
    showLogs(lines);
  });
}

function stopRealTimeLogs() {
  if (state.realTimeLogRef !== undefined) {
    state.realTimeLogRef.off();
    state.realTimeLogRef = undefined;
  }
}

function showLogs(lines) {
  const keys = Object.keys(lines).sort();
  for (var key of keys) {
    const date = new Date(null);
    date.setSeconds(parseInt(key.substr(0, 6), 16) / 1000);
    const timeString = date.toISOString().substr(11, 8);
    const isStderr = key[6] == 'e';
    let line = `[${timeString}] ${lines[key]}`;
    if (isStderr) line = `\u001b[33m${line}\u001b[0m`;
    state.termLines.push(line);
  }
  m.redraw();
  return keys[keys.length - 1];
}


main();