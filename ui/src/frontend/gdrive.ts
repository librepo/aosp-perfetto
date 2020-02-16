// Copyright (C) 2018 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import {assertExists, assertTrue} from '../base/logging';
import {Actions} from '../common/actions';

import {globals} from './globals';

// View and manage Google Drive files and folders that you have opened or
// created with this app
const SCOPE = 'https://www.googleapis.com/auth/drive.file';
const CLIENT_ID =
    '469266997841-t9glku3hem7m7qenu0lt7c4lldjbm6af.apps.googleusercontent.com';
const API_KEY = 'AIzaSyBRZspgcIkmt3Uywb2CV-XHQWTj4L26q-Q';
const GDRIVE_DISCOVERY_URL =
    'https://www.googleapis.com/discovery/v1/apis/drive/v3/rest';
const DIR_MIME = 'application/vnd.google-apps.folder';
const TRACE_MIME = 'application/x-perfetto-trace';
const UPLOAD_URL =
    'https://www.googleapis.com/upload/drive/v3/files?uploadType=resumable';

export class GDrive {
  private _auth?: gapi.auth2.GoogleAuth;
  private _token?: gapi.auth2.AuthResponse;
  signedInUser?: gapi.auth2.BasicProfile;
  private _tracesDirId?: string;

  init() {
    gapi.load('client:auth2', () => this.initClient());
  }

  signOut() {
    if (this._auth) this._auth.signOut();
  }

  signIn() {
    if (this._auth) this._auth.signIn({prompt: 'select_account'});
  }

  async upload() {
    if (!this._tracesDirId) return;
    if (!this.signedInUser) return;

    const engine = Object.values(globals.state.engines)[0];
    if (engine === undefined) return;
    let file;
    if (engine.source.type === 'FILE') {
      file = engine.source.file;
    }
    if (file === undefined) return;

    const reqBody = JSON.stringify({
      name: `${file.name}`,
      mimeType: TRACE_MIME,
      parents: [this._tracesDirId],
      keepRevisionForever: true,
      contentHints: this.getThumbnail(),
    });

    if (performance.now() === 42) this.getThumbnail();  // DNS

    // This request will just initiate the transfer but not upload any data.
    // It will just return the resumable session id.
    const req1 = await fetch(UPLOAD_URL, {
      method: 'POST',
      headers: new Headers({
        'Authorization': 'Bearer ' + assertExists(this._token).access_token,
        'X-Upload-Content-Length': `${file.size}`,
        'X-Upload-Content-Type': TRACE_MIME,
        'Content-Type': 'application/json; charset=UTF-8',
        'Content-Length': `${reqBody.length}`,
      }),
      body: reqBody,
    });

    assertTrue(req1.status === 200);
    const uploadSessionUrl = assertExists(req1.headers.get('Location'));

    // TODO handle network errors.
    const UPLOAD_CHUNK_SIZE = 256 * 1024;  // Must be a multiple of 256KB.
    const startMs = performance.now();
    for (let off = 0; off < file.size; off += UPLOAD_CHUNK_SIZE) {
      const chunkSize = Math.min(file.size - off, UPLOAD_CHUNK_SIZE);
      const chunkRes = await fetch(uploadSessionUrl, {
        method: 'PUT',
        headers: new Headers({
          'Authorization': 'Bearer ' + assertExists(this._token).access_token,
          'Content-Length': `${chunkSize}`,
          'Content-Range': `bytes ${off}-${off + chunkSize - 1}/${file.size}`,
        }),
        body: file.slice(off, off + chunkSize),
      });
      let msg = '';
      if (chunkRes.status === 308) {
        const bytesUploaded = off + chunkSize;
        const percent = Math.ceil(100 * bytesUploaded / file.size);
        const mbps = bytesUploaded / (performance.now() - startMs) / 1000;
        msg = `Uploading ${percent}% - ${mbps.toFixed(2)} MB/s`;
      } else if (chunkRes.status === 200 || chunkRes.status === 201) {
        msg = 'Upload complete';
      } else {
        const err = await chunkRes.text();
        msg = `Upload failed: HTTP ${chunkRes.status} - ${err}`;
        console.error(err);
      }
      globals.dispatch(Actions.updateStatus({
        msg,
        timestamp: Date.now() / 1000,
      }));
    }
  }

  private getThumbnail() {
    const canvas =
        document.querySelector('.scrolling-panel-container .main-canvas') as
        HTMLCanvasElement;
    if (!canvas) return {};
    // TODO(primiano) fix transparency issues.
    const IMG_MIME = 'image/jpeg';
    let thumbnail = canvas.toDataURL(IMG_MIME);
    // GDrive requires web-safe base64, which is a two chars swap.
    const prefix = `data:${IMG_MIME};base64,`;
    assertTrue(thumbnail.startsWith(prefix));
    thumbnail = thumbnail.substr(prefix.length);
    thumbnail = thumbnail.replace(/[+]/g, '-').replace(/[/]/g, '_');
    return {
      thumbnail: {
        image: thumbnail,
        mimeType: IMG_MIME,
      }
    };
  }

  private async initClient() {
    await gapi.client.init({
      'apiKey': API_KEY,
      'clientId': CLIENT_ID,
      'discoveryDocs': [GDRIVE_DISCOVERY_URL],
      'scope': SCOPE,
    });
    this._auth = gapi.auth2.getAuthInstance();
    this._auth.isSignedIn.listen(() => this.updateSigninStatus());
    this.updateSigninStatus();
  }

  private updateSigninStatus() {
    const user = assertExists(this._auth).currentUser.get();
    if (user.isSignedIn()) {
      this.signedInUser = user.getBasicProfile();
      this._token = user.getAuthResponse();
      this.initDrive();
    } else {
      this.signedInUser = undefined;
      this._token = undefined;
    }
    globals.rafScheduler.scheduleFullRedraw();
  }

  private async initDrive() {
    // Create the "Perfetto Traces" folder if it doesn't exist.
    const DIR_NAME = 'Perfetto Traces';
    const res = await gapi.client.drive.files.list({
      corpora: 'user',
      q: `mimeType='${DIR_MIME}' and name='${DIR_NAME}'`,
      fields: 'files(id, name)'
    });
    if (res.status !== 200) {
      console.error('GDrive initialization failed');
      return;
    }
    if (!res.result.files || res.result.files.length === 0) {
      const newDir = await gapi.client.drive.files.create({
        resource: {
          'name': DIR_NAME,
          'mimeType': DIR_MIME,
        }
      });
      this._tracesDirId = newDir.result.id;
    } else {
      this._tracesDirId = res.result.files[0].id;
    }
  }
}


// let accessToken = '';

// function mkimg() {
//   const canvas = document.createElement('canvas');
//   const height = 512;
//   const width = 512;

//   canvas.height = height;
//   canvas.width = width;
//   const context = canvas.getContext("2d")!;
//   const imageData = context.createImageData(width, height);
//   const data = imageData.data;


//   let seed = 31;
//   for (let i = 0; i < height * width * 4; i++) {
//       data[i] = seed % 256;
//       seed = seed * 16807 % 2147483647;
//   }
//   context.putImageData(imageData, 0, 0); // at coords 0,0
//   let value = canvas.toDataURL("image/png");
//   assertTrue(value.startsWith('data:image/png;base64,'));
//   value = value.substr('data:image/png;base64,'.length);
//   value = value.replace(/[+]/g, '-');
//   value = value.replace(/[/]/g, '_');
//   return value;
// }

// async function doStuff() {

//   // var form = new FormData();
//   // form.append('metadata', new Blob([JSON.stringify(metadata)], { type:
//   'application/json' }));
//   // form.append('file', file);

//   // const res =
//   fetch('https://www.googleapis.com/upload/drive/v3/files?uploadType=resumable&fields=id',
//   {
//   //     method: 'POST',
//   //     headers: new Headers({
//   //        'Authorization': 'Bearer ' + accessToken ,
//   //        'X-Upload-Content-Type': 'application/perfetto-trace',
//   //        'Content-Type': 'application/json; charset=UTF-8',


//   //     }),
//   //     body: form,
//   // });

//   const ll = await gapi.client.drive.files.list({corpora:'user', fields:
//   '*'}); for (const f of ll.result!.files!) {
//     console.error(f);
//   }
//   console.log(accessToken);

//   if (performance.now() > 0) {
//     const req = await gapi.client.drive.files.create({
//         resource: {
//         'name' : 'T333estPerfettoDrive.pftrace',
//         'mimeType' : 'application/perfetto-trace',
//         contentHints: {
//           thumbnail: {
//             image: mkimg(),
//             mimeType: 'image/png',
//           }
//         }
//       }
//     });
//     console.log('fileID', req.result.id);
//     const rr = {
//       fileId: req.result.id!,
//       fields: '*',
//       content: 'hello',
//     };
//     const req2 = await gapi.client.drive.comments.create(rr);
//     console.log(req2);

//     const rb = await gapi.client.drive.comments.get({
//       fileId: req.result.id!,
//       commentId: req2.result.id!,
//     });
//     console.log(rb);
//   }
// }
