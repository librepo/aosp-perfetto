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

import {DetailsPanel, TabDescriptor} from '../public';

export class TabManager {
  private _registry = new Map<string, TabDescriptor>();
  private _detailsPanelsRegistry = new Set<DetailsPanel>();

  get registry(): Map<string, TabDescriptor> {
    return this._registry;
  }

  get detailsPanelRegistry(): Set<DetailsPanel> {
    return this._detailsPanelsRegistry;
  }

  resolveTab(uri: string): TabDescriptor|undefined {
    return this.registry.get(uri);
  }

  get tabs(): TabDescriptor[] {
    return Array.from(this._registry.values());
  }

  get detailsPanels(): DetailsPanel[] {
    return Array.from(this._detailsPanelsRegistry.values());
  }
}
