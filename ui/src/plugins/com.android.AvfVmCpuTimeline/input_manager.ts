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

import {Engine} from '../../trace_processor/engine';
import {NUM, STR_NULL} from '../../trace_processor/query_result';

export class InputManager {
  maxAttempts: number = 3;
  defaultValue: number = 0;
  availableTargets: Map<number, string> = new Map<number, string>();

  async initializeAvailableTargets(engine: Engine) {
    console.log("inputManager:initializeAvailableTargets() called...");
    this.availableTargets.clear();

    await this.findValidTargets(engine);
    console.log("AvailableTargets", this.availableTargets);
    this.defaultValue = this.availableTargets.keys().next().value;
    console.log("DefaultValue", this.defaultValue);
  }
  
  async findValidTargets(engine: Engine) {
    console.log("inputManager:findValidTargets() called...");
    const queryResult = await engine.query(`
    select
    sched.id as id,
    utid as thread_id,
    thread.name as thread_name
    from sched
    join thread using (utid)
    where thread_name like '%vhost%' or thread_name like '%vcpu%'
    `);
    console.log("queryResult", queryResult);

    const qRow = queryResult.iter({
      id: NUM,
      thread_id: NUM,
      thread_name: STR_NULL,
    });
    console.log("qRow", qRow);
    while (qRow.valid()) {
      if (!this.availableTargets.has(qRow.thread_id)) {
        // collect unique thread_id in the available targets map
	console.log("Adding to AvailableTargets", qRow.thread_id, qRow.thread_name);
        this.availableTargets.set(qRow.thread_id, String(qRow.thread_name));
      }
      qRow.next();
    }
  }
  
  async getUserInput(): Promise<number> {
    let attempts = 0;

    while (attempts < this.maxAttempts) {
      const input = prompt(
        `Enter targetID (Attempts left: ${this.maxAttempts - attempts}):`,
      );
      if (input !== null) {
        const checkId = Number(input);
        if ((!isNaN(checkId)) && this.isValidId(checkId)) {
	  return checkId;
        } else {
          alert('Invalid number. Try again...');
        }
      }
      attempts++;
    }

    alert(`Max attempts reached. Using default value: ${this.defaultValue}`);
    return this.defaultValue;
  }

  private alertNoHits() {
    let message = 'Selected target had no hits in database!!\n';
    message += 'Available target IDs are:\n';
    this.availableTargets.forEach((id, name) => {
      message += `${id} : ${name}\n`;
    });

    // Show the message in an alert box
    alert(message);
  }

  private isValidId(checkId: number): boolean {
    if (this.availableTargets.has(checkId)) {
      return true;
    } else {
      this.alertNoHits();
      return false;
    }
  }
}

