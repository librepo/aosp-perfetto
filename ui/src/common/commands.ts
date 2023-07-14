// Copyright (C) 2023 The Android Open Source Project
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

import {Command} from '../public';

export interface CommandSource {
  commands(): Command[];
}

export interface FilteredCommand {
  command: Command;
  groups: {matching: boolean, segment: string}[];
}

export class CommandManager {
  private commandSources: CommandSource[] = [];

  registerCommandSource(cs: CommandSource) {
    this.commandSources.push(cs);
  }

  get commands(): Command[] {
    return this.commandSources.flatMap((source) => source.commands());
  }

  runCommand(id: string, ...args: any[]): void {
    const cmd = this.commands.find((cmd) => cmd.id === id);
    if (cmd) {
      cmd.callback(...args);
    } else {
      console.error(`No such command: ${id}`);
    }
  }

  // Returns a list of commands that match the search term, along with a list
  // of segments.
  fuzzyFilterCommands(searchTerm: string): FilteredCommand[] {
    // searchTerm matches name if (ignoring case) all characters from
    // searchTerm appear in name in the same order although not necessarily
    // contiguously.
    const escape = (c: string) => c.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
    const regex =
        Array.from(searchTerm).map(escape).map((s) => `(${s})`).join('(.*?)');
    const re = new RegExp(`(.*)${regex}(.*)`, 'i');
    return this.commands.reduce((filtered: FilteredCommand[], cmd) => {
      const result = cmd.name.match(re);
      if (result) {
        result.shift();
        const segments = result.map((s, i) => {
          return {matching: i % 2 === 1, segment: s};
        });
        return filtered.concat({command: cmd, groups: segments});
      } else {
        return filtered;
      }
    }, []);
  }
}
