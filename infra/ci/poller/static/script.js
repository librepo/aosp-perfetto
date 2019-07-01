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
  link.href = `/logs/${jobId}`;
  const jobStatus = job['status'];
  link.title = jobStatus + ' [' + job['name'] + ']';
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
  let table = document.getElementById('cls');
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
  // Fetch the CLs and the corresponding status for the Travis jobs.
  GetColumnIndexes();
  // CreateRowForBranch('master', REPO_URL, '*** master branch ***', 'MASTER', '', '');
  LoadGerritCLs();
}