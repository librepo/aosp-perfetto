// Copyright (C) 2024 The Android Open Source Project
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

import {assertExists} from '../base/logging';
import {Actions} from '../common/actions';
import {ConversionJobStatus} from '../common/conversion_jobs';
import {serializeAppState} from '../common/state_serialization';
import {
  BUCKET_NAME,
  MIME_BINARY,
  MIME_JSON,
  TraceGcsUploader,
} from '../common/upload_utils';
import {globals} from './globals';
import {
  publishConversionJobStatusUpdate,
  publishPermalinkHash,
} from './publish';

interface PermalinkJson {
  traceUrl?: string;
  appState?: {};
}

export async function createPermalink(): Promise<void> {
  const jobName = 'create_permalink';
  publishConversionJobStatusUpdate({
    jobName,
    jobStatus: ConversionJobStatus.InProgress,
  });

  try {
    const hash = await createPermalinkInternal();
    publishPermalinkHash(hash);
  } finally {
    publishConversionJobStatusUpdate({
      jobName,
      jobStatus: ConversionJobStatus.NotRunning,
    });
  }
}

// Returns the file name, not the full url (i.e. the name of the GCS object).
async function createPermalinkInternal(): Promise<string> {
  let traceUrl = '';
  const engine = assertExists(globals.getCurrentEngine());
  let dataToUpload: File | ArrayBuffer | undefined = undefined;
  let traceName = `trace ${engine.id}`;
  if (engine.source.type === 'FILE') {
    dataToUpload = engine.source.file;
    traceName = dataToUpload.name;
  } else if (engine.source.type === 'ARRAY_BUFFER') {
    dataToUpload = engine.source.buffer;
  } else if (engine.source.type === 'URL') {
    traceUrl = engine.source.url;
  } else {
    throw new Error(`Cannot share trace ${JSON.stringify(engine.source)}`);
  }

  // Upload the trace file, unless it's already uploaded (type == 'URL').
  // Internally TraceGcsUploader will skip the upload if an object with the
  // same hash exists already.
  if (dataToUpload !== undefined) {
    updateStatus(`Uploading ${traceName}`);
    const uploader: TraceGcsUploader = new TraceGcsUploader(
      dataToUpload,
      MIME_BINARY,
      () => reportUpdateProgress(uploader),
    );
    await uploader.waitForCompletion();
    traceUrl = uploader.uploadedUrl;
  }

  // Serialize the App state and bundle it with the freshly uploaded trace URL.
  // Upload this as a JSON object.
  updateStatus(`Creating permalink...`);
  const permalinkData: PermalinkJson = {
    traceUrl,
    appState: serializeAppState(),
  };
  const uploader: TraceGcsUploader = new TraceGcsUploader(
    JSON.stringify(permalinkData),
    MIME_JSON,
    () => reportUpdateProgress(uploader),
  );
  await uploader.waitForCompletion();

  // Return only the file name, not the full URL.
  return uploader.uploadedUrl.split('/').slice(-1)[0];
}

function reportUpdateProgress(uploader: TraceGcsUploader) {
  switch (uploader.state) {
    case 'UPLOADING':
      const statusTxt = `Uploading ${uploader.getEtaString()}`;
      updateStatus(statusTxt);
      break;
    case 'ERROR':
      updateStatus(`Upload failed ${uploader.error}`);
      break;
    default:
      break;
  } // switch (state)
}

/**
 * Loads a permalink from Google Cloud Storage.
 * This is invoked when passing !#?s=hash to URL.
 * @param hash the file name of the cloud storage object. This is expected to
 * be a JSON file that respects the schema defined by @type SerializedPermalink.
 * @see state_serialization.ts
 */
export async function loadPermalink(hash: string): Promise<void> {
  // Otherwise, this is a request to load the permalink.
  const url = `https://storage.googleapis.com/${BUCKET_NAME}/${hash}`;
  const response = await fetch(url);
  if (!response.ok) {
    throw new Error(`Could not fetch permalink.\n URL: ${url}`);
  }
  const text = await response.text();
  const permalink = JSON.parse(text) as PermalinkJson;

  if (permalink.appState) {
    globals.restoreAppStateAfterTraceLoad = permalink.appState;
  }
  if (permalink.traceUrl) {
    globals.dispatch(Actions.openTraceFromUrl({url: permalink.traceUrl}));
  }
}

// function upgradeState(state: State): State {
//   if (state.engine !== undefined && state.engine.source.type !== 'URL') {
//     // All permalink traces should be modified to have a source.type=URL
//     // pointing to the uploaded trace. Due to a bug in some older version
//     // of the UI (b/327049372), an upload failure can end up with a state that
//     // has type=FILE but a null file object. If this happens, invalidate the
//     // trace and show a message.
//     showModal({
//       title: 'Cannot load trace permalink',
//       content: m(
//         'div',
//         'The permalink stored on the server is corrupted ' +
//           'and cannot be loaded.',
//       ),
//     });
//     return createEmptyState();
//   }

//   if (state.version !== STATE_VERSION) {
//     const newState = createEmptyState();
//     // Old permalinks from state versions prior to version 24
//     // have multiple engines of which only one is identified as the
//     // current engine via currentEngineId. Handle this case:
//     if (isMultiEngineState(state)) {
//       const engineId = state.currentEngineId;
//       if (engineId !== undefined) {
//         newState.engine = state.engines[engineId];
//       }
//     } else {
//       newState.engine = state.engine;
//     }

//     if (newState.engine !== undefined) {
//       newState.engine.ready = false;
//     }
//     const message =
//       `Unable to parse old state version. Discarding state ` +
//       `and loading trace.`;
//     console.warn(message);
//     updateStatus(message);
//     return newState;
//   } else {
//     // Loaded state is presumed to be compatible with the State type
//     // definition in the app. However, a non-serializable part has to be
//     // recreated.
//     state.nonSerializableState = createEmptyNonSerializableState();
//   }
//   return state;
// }

function updateStatus(msg: string): void {
  // TODO(hjd): Unify loading updates.
  globals.dispatch(
    Actions.updateStatus({
      msg,
      timestamp: Date.now() / 1000,
    }),
  );
}
