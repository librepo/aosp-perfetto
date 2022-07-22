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

import { Actions } from '../common/actions';
import { Engine } from '../common/engine';
import { QueryError, STR } from '../common/query_result';
import { publishDumpsysResult } from '../frontend/publish';

import { Controller } from './controller';
import { globals } from './globals';

export class DumpsysController extends Controller<'main'> {
  private engine: Engine;
  private currentlyRunningDump?: string;

  constructor(args: { engine: Engine }) {
    super('main');
    this.engine = args.engine;
    this.run();
  }

  private async fetchDumpsys(service_name: string) {
    if (service_name === this.currentlyRunningDump) return;
    this.currentlyRunningDump = service_name;
    try {
      const dumpsysResult = await this.engine.query(
        `select dump from android_dumpsys where service_name = "${service_name}"`);
      const dump = dumpsysResult.firstRow({dump: STR}).dump
      publishDumpsysResult({
        service_name,
        resultString: dump,
      });
    } catch (e) {
      if (e instanceof QueryError) {
        publishDumpsysResult({ service_name, error: e.message });
      } else {
        throw e;
      }
    }
    globals.dispatch(Actions.resetRequestedDump({ service_name }));
    this.currentlyRunningDump = undefined;
  }

  run() {
    const { requestedDumpsys } = globals.state.dumpsys;
    if (!requestedDumpsys) return;
    this.fetchDumpsys(requestedDumpsys);
  }
}
