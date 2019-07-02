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

let botIndex = {};

firebase.initializeApp({databaseURL: DB });

// Builds a map of bot name -> column index, e.g.:
// {'linux-clang-x86_64-relese' -> 1, 'android-clang-arm-debug' -> 2}.
function GetColumnIndexes() {
  const cols = document.getElementById('cls_header').children;
  for (let i = 0; i < cols.length; i++) {
    const id = cols[i].id;
    if (id)
      botIndex[id] = i + 4 /* 4 = subject...updated columns */;
  }
}

async function GetCIStatusForJob(jobId, div) {
  let ref = firebase.database().ref(`/ci/jobs/${jobId}`).once('value');
  const job = (await ref).val();
  if (!job) return;
  let link = document.createElement('a');
  link.href = `#!/logs/${jobId}`;
  const jobStatus = job['status'];
  link.title = `${jobStatus} [${jobId}]`;
  link.classList.add(jobStatus);
  if (jobStatus == 'COMPLETED') {
    link.innerHTML = '<i class="material-icons">check_circle</i>';
  } else if (jobStatus == 'STARTED') {
    link.innerHTML = '<i class="material-icons">autorenew</i>';
  } else if (jobStatus == 'QUEUED') {
    link.innerHTML = '<i class="material-icons">hourglass_full</i>';
  } else {
    link.innerHTML = '<i class="material-icons">bug_report</i>';
  }
  link.addEventListener('mouseover', () => showLogTail(jobId) );

  let td = div.children[botIndex[job['type']]];
  if (td === undefined) return;
  td.innerHTML = '';
  td.appendChild(link);
}

async function GetCIStatusForCl(clNum, psNum, div) {
  const ref = firebase.database().ref(`/ci/cls/${clNum}/${psNum}`);
  const resp = (await ref.once('value')).val();
  if (!resp)
    return;
  for (const jobId in resp.jobs)
    GetCIStatusForJob(jobId, div);
}

function CreateRowForCl(clNum, psNum, href, subject, status, author, updated) {
  let table = document.querySelector('.cls-table tbody');
  let tr = document.createElement('tr');
  tr.classList.add(status);

  let link = document.createElement('a');
  link.href = href;
  link.innerText = subject;
  let td = document.createElement('td');
  td.appendChild(link);
  tr.appendChild(td);

  td = document.createElement('td');
  td.innerText = status;
  tr.appendChild(td);

  td = document.createElement('td');
  td.innerText = author;
  tr.appendChild(td);

  td = document.createElement('td');
  td.innerText = updated;
  tr.appendChild(td);

  for (let _ in botIndex) {
    td = document.createElement('td');
    td.classList.add('job');
    tr.appendChild(td);
  }
  table.appendChild(tr);
  GetCIStatusForCl(clNum, psNum, tr);
}

async function LoadGerritCLs() {
  const response = await fetch(CHANGES_URL);
  if (response.status != 200) throw 'Unable to make request to Gerrit';
  const cls = JSON.parse(await response.text());
  document.querySelector('.cls-table tbody').innerHTML = '';
  for (const cl of cls) {
    const clNum = cl._number;
    const revHash = Object.keys(cl.revisions)[0]
    const psNum = cl.revisions[revHash]._number;
    const branch = `changes/${clNum}`;
    const href = `${GERRIT_REVIEW_URL}/+/${clNum}/${psNum}`;
    const lastUpdate = new Date(cl.updated + ' UTC');
    const lastUpdateMins = Math.ceil((Date.now() - lastUpdate) / 60000);
    const owner = cl.owner.email.replace('@google.com', '@');
    let lastUpdateText = '';
    if (lastUpdateMins < 60)
      lastUpdateText = lastUpdateMins + ' mins ago';
    else if (lastUpdateMins < 60 * 24)
      lastUpdateText = Math.ceil(lastUpdateMins / 60) + ' hours ago';
    else
      lastUpdateText = lastUpdate.toLocaleDateString();
    CreateRowForCl(clNum, psNum, href, cl.subject, cl.status, owner, lastUpdateText);
  }
}


function RenderClsList() {
  GetColumnIndexes();
  // CreateRowForBranch('master', REPO_URL, '*** master branch ***', 'MASTER', '', '');
  LoadGerritCLs();
}

async function showLogTail(jobId) {
  const TAIL=20;
  term.clear();
  term.write(`Fetching last ${TAIL} lines for ${jobId}.\r\n`);
  term.write(`Click on the CI icon to see the full log.\r\n`);
  const ref = firebase.database().ref(`/ci/logs/${jobId}`);
  const logs = (await ref.orderByKey().limitToLast(TAIL).once('value')).val();
  drawLogs(logs);
}


async function showFullLog(jobId) {
  document.getElementById('term-container').classList.add('maximized');
  term.clear();
  term.fit();
  term.write(`Fetching full for ${jobId} ... \r\n`);
  let ref = firebase.database().ref(`/ci/logs/${jobId}`).orderByKey();
  let lastKey = '';

  // Fetch all existing lines in batch.
  const BATCH = 1000;
  for (; ;) {
    const batchRef = ref.startAt(`${lastKey}!`).limitToFirst(BATCH);
    const logs = (await batchRef.once('value')).val();
    if (!logs)
      break;
    const keys = Object.keys(logs).sort();
    lastKey = keys[keys.length - 1];
    drawLogs(logs);
  }

  // Start real time monitoring.
  ref.startAt(`${lastKey}!`).on('value', log => drawLogs(log.val() || {}));
}


function drawLogs(lines) {
  const keys = Object.keys(lines).sort();
  for (var key of keys) {
    const date = new Date(null);
    date.setSeconds(parseInt(key.substr(0, 6), 16) / 1000);
    const timeString = date.toISOString().substr(11, 8);
    const isStderr = key[6] == 'e';
    let line = `[${timeString}] ${lines[key]}`;
    if (isStderr) line = `\u001b[33m${line}\u001b[0m`;
    term.write(line + '\r\n');
  }
}


function jsonToString(obj, indent) {
  let txt = '';
  for (const key in obj) {
    const val = obj[key];
    const space = ' '.repeat(indent * 4);
    if (val instanceof Object) {
      txt += `${space}${key}:\n${jsonToString(val, indent+1)}`;
    } else {
      txt += `${space}${key}: ${obj[key]}\n`;
    }
  }
  return txt;
}

async function appendJobsList(title, jobs) {
  let txt = '';
  for (var jobId of Object.keys(jobs || {})) {
    var resp = await firebase.database().ref(`/ci/jobs/${jobId}`).once('value');
    const job = resp.val();
    txt += `${jobId}\n${jsonToString(job, 1)}\n`;
  }
  document.querySelector('#jobs').innerHTML += `<h2>${title}</h2><pre>${txt}</pre>`;
}

async function loadJobsStatus() {
  const db = firebase.database();
  document.querySelector('#jobs').innerHTML = 'Fetching queued jobs ...';

  let ref = await db.ref(`/ci/jobs_running`).once('value');
  document.querySelector('#jobs').innerHTML = '';
  await appendJobsList('Jobs running', ref.val());

  ref = await db.ref(`/ci/jobs_queued`).once('value');
  await appendJobsList('Jobs queued', ref.val());

  ref = await db.ref(`/ci/jobs/`).orderByKey().limitToLast(20).once('value');
  await appendJobsList('Last 20 jobs', ref.val());
}

function loadPageFromFragment() {
  const container = document.getElementById('main-scrolling-container');
  let id = 'cls';
  if (location.hash.startsWith('#!/')) {
    const hash = location.hash.split('/')[1];
    if (container.querySelector(`#${hash}`)) {
      id = hash;
    }
  }

  if (id !== 'logs') {
    document.getElementById('term-container').classList.remove('maximized');
    document.getElementById('term-container').style.height='100px';
    term.fit();
    document.getElementById('term-container').style.height='';
  }

  if (id === 'cls') {
    RenderClsList();
  } else if (id === 'jobs') {
    loadJobsStatus();
  } else if (id === 'logs') {
    showFullLog(location.hash.split('/')[2]);
  }

  for (const child of container.children) {
    child.style.display = child.id === id ? 'block' : 'none';
  }
}

Terminal.applyAddon(fit);
Terminal.applyAddon(search);
const term = new Terminal({rows: 6, fontSize: 12, scrollback: 100000 });
term.open(document.getElementById('term'));
term.fit();
term.write('Hover a CL icon to see the log tail.\r\n');
term.write('Click on it to load the full log.\r\n');

loadPageFromFragment();
window.addEventListener('hashchange', () => { loadPageFromFragment(); } );