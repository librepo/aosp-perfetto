// Copyright (C) 2022 The Android Open Source Project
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

import {assertExists} from '../../../base/logging';
import {globals} from '../../../frontend/globals';

import {AdbKey} from './adb_auth';

// type guard for PasswordCredential
function isPasswordCredential(cred: Credential|
                              null): cred is PasswordCredential {
  return cred !== null && (cred as PasswordCredential).password !== null;
}

interface KeyRetrieval {
  key: AdbKey;
  isNewKey: boolean;
}

export class AdbKeyManager {
  private key?: AdbKey;

  // Finds a key, by priority:
  // - looking in memory (i.e. this.key)
  // - looking in the credential store
  // - and finally creating one from scratch if needed
  async getKey(): Promise<KeyRetrieval> {
    let isNewKey = false;
    // 1. If we have a private key in memory, we return it.
    if (this.key) {
      return {key: this.key, isNewKey};
    }

    // 2. We try to get the private key from the browser.
    // The mediation is set as 'optional', because we use
    // 'preventSilentAccess', which sometimes requests the user to click
    // on a button to allow the auth, but sometimes only shows a
    // notification and does not require the user to click on anything.
    // If we had set mediation to 'required', the user would have been
    // asked to click on a button every time.
    if ('PasswordCredential' in window) {
      const options: PasswordCredentialRequestOptions = {
        password: true,
        mediation: 'optional',
      };
      const credential = await navigator.credentials.get(options);
      if (isPasswordCredential(credential)) {
        this.key = AdbKey.DeserializeKey(credential.password);
        return {key: this.key, isNewKey};
      }
    }

    // 3. We generate a new key pair.
    this.key = await AdbKey.GenerateNewKeyPair();
    isNewKey = true;
    return {key: this.key, isNewKey};
  }

  // Update credential store if needed. This method should be called when
  // sending the public key to the device.
  async maybeStoreKey(): Promise<void> {
    if (!('PasswordCredential' in window)) {
      return;
    }
    const credential = new PasswordCredential({
      id: 'webusb-adb-key',
      password: assertExists(this.key).serializeKey(),
      name: 'WebUSB ADB Key',
      iconURL: `${globals.root}assets/favicon.png`
    });
    await navigator.credentials.store(credential);
    // 'preventSilentAccess' guarantees the user is always notified when
    // credentials are accessed. Sometimes the user is asked to click a button
    // and other times only a notification is shown temporarily.
    await navigator.credentials.preventSilentAccess();
  }
}
