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
import {NUM, STR} from '../../trace_processor/query_result';

export class InputManager {
  private defaultTarget = 0;
  private validTargets = new Map<number, string>();

  async establishValidTargets(engine: Engine) {
    this.validTargets.clear();

    await this.findValidTargets(engine);
    this.defaultTarget = this.validTargets.keys().next().value;
  }

  async findValidTargets(engine: Engine) {
    const queryResult = await engine.query(`
      SELECT
        sched.id as id,
        utid,
        thread.name as threadName
      FROM sched
      JOIN thread
        USING (utid)
      WHERE threadName LIKE '%vhost%' OR threadName LIKE '%vcpu%'
    `);

    const qRow = queryResult.iter({
      id: NUM,
      utid: NUM,
      threadName: STR,
    });
    while (qRow.valid()) {
      if (!this.validTargets.has(qRow.utid)) {
        // collect unique thread.utid in the available targets map
        this.validTargets.set(qRow.utid, qRow.threadName);
      }
      qRow.next();
    }
  }

  async selectValidTarget(): Promise<number> {
    const input = prompt(this.prepareSelectMessage());
    if (input !== null) {
      const checkId = Number(input);
      if (!isNaN(checkId) && this.validTargets.has(checkId)) {
        return checkId;
      }
    }

    alert(
      `Invalid Target selected! Using default value: ${this.defaultTarget}`,
    );
    return this.defaultTarget;
  }

  private prepareSelectMessage(): string {
    let message = 'Available target IDs are:\n';
    this.validTargets.forEach((id, name) => {
      message += `${id} : ${name}\n`;
    });
    message += `\nEnter targetID:`;
    return message;
  }
}
