// Copyright (C) 2025 The Android Open Source Project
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

export class InputManager {
  private maxAttempts: number;
  private defaultValue: number;

  constructor() {
    this.maxAttempts = 3;
    this.defaultValue = 0;
  }

  async getUserInput(): Promise<number> {
    let attempts = 0;

    while (attempts < this.maxAttempts) {
      const input = prompt(
        `Enter targetID (Attempts left: ${this.maxAttempts - attempts}):`,
      );
      if (input !== null) {
        const checkId = Number(input);
        if (!isNaN(checkId)) {
          return checkId; // Valid ID found, return it
        } else {
          alert('Invalid number. Try again...');
        }
      }
      attempts++;
    }

    alert(`Max attempts reached. Using default value: ${this.defaultValue}`);
    return this.defaultValue;
  }

  async alertNoHits(availableTargets: Map<number, string>) {
    let message = 'Selected target had no hits in database!!\n';
    message += 'Available target IDs are:\n';
    availableTargets.forEach((id, name) => {
      message += `${id} : ${name}\n`;
    });

    // Show the message in an alert box
    alert(message);
  }
}
