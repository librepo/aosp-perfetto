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

export class Cpu {
  readonly ucpu: number;
  readonly cpu: number;
  readonly machine: number | null;

  constructor(ucpu: number, cpu: number, machine: number | null) {
    this.ucpu = ucpu;
    this.cpu = cpu;
    this.machine = machine;
  }

  public machineLabel(): string {
    return getMachineLabel(this.machine);
  }
}

export function getMachineLabel(machine: number | null): string {
  return machine != null && machine > 0 ? ` (machine ${machine})` : '';
}
