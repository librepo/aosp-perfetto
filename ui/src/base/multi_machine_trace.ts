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

// TODO(chinglinyu): the following imports are not allowed. Find a way to make
// this work.
import {Trace} from '../public/trace';
import {NUM, NUM_NULL} from '../trace_processor/query_result';

export class Cpu {
  readonly ucpu: number;
  readonly cpu: number;
  readonly machine: number|null;

  constructor(ucpu: number, cpu: number, machine: number|null) {
    this.ucpu = ucpu;
    this.cpu = cpu;
    this.machine = machine;
  }

  public machineLabel(): string {
    return getMachineLabel(this.machine);
  }
}

// TODO(chinglinyu): this class requires query processing. Find a place to make
// this work.
export class ProcessMachineLabels {
  // upid -> machine (number or null).
  private map = new Map<number, number|null>();
  private loaded = false;

  public async load(ctx: Trace): Promise<void> {
    if (this.loaded)
      return;
    const queryRes =
        await ctx.engine.query(`select upid, machine_id from process`);
    const it = queryRes.iter({upid: NUM, machine_id: NUM_NULL});
    for (; it.valid(); it.next()) {
      this.map.set(it.upid, it.machine_id)
    }

    this.loaded = true;
  }

  public getMachine(upid: number|null): number|null {
    if (upid === null)
      return null;
    return this.map.get(upid) ?? null;
  }

  public getMachineLabel(upid: number|null): string {
    if (upid === null)
      return '';
    const machine = this.map.get(upid) ?? null;
    return getMachineLabel(machine);
  }
}

export function getMachineLabel(machine: number|null): string {
  return machine ? ` (machine ${machine})` : '';
}

export const processMachineLabels = new ProcessMachineLabels();
