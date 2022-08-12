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

import {v4 as uuidv4} from 'uuid';

import {Engine} from '../common/engine';
import {Registry} from '../common/registry';

export interface NewDetailsPanelArgs {
  engine: Engine;
  panelTag?: string;
  uuid: string;
  config: {};
}

// Interface for allowing registration and creation of details panels.
// See comments on |TrackCreator| for more details.
export interface DetailsPanelCreator {
  readonly kind: string;

  create(args: NewDetailsPanelArgs): DetailsPanel;
}

export const detailsPanelRegistry =
    Registry.kindRegistry<DetailsPanelCreator>();

// Controlling a details panel, which is shown as a separate tab in the bottom
// panel in the Perfetto UI.
export abstract class DetailsPanel<Config = {}> {
  // Config for this details panel. Should be serializable.
  protected readonly config: Config;
  // Engine for running queries and fetching additional data.
  protected readonly engine: Engine;
  // Optional panel tag, which is used to ensure that only one panel
  // with the same tag can exist - adding a new panel with the same tag
  // (e.g. 'current_selection') would close the previous one. This
  // also can be used to close existing panel.
  readonly panelTag?: string;
  // Unique id for this details panel. Can be used to close previously opened
  // panel
  readonly uuid: string;

  constructor(args: NewDetailsPanelArgs) {
    this.config = args.config as Config;
    this.engine = args.engine;
    this.panelTag = args.panelTag;
    this.uuid = args.uuid;
  }

  // Entry point for customisation of the displayed title for this panel.
  abstract getTitle(): string;

  // Generate a mithril node for this component.
  // FIXME: This should be PanelVNode, but typescript generics are not helping.
  abstract view(): any;
}

export type AddPanelArgs = {
  kind: string; config: {};
  panelTag?: string;
};

export type AddPanelResult = {
  uuid: string;
}

export class DetailsPanels {
  panels: DetailsPanel[] = [];
  private engine: Engine;

  constructor(engine: Engine) {
    this.engine = engine;
  }

  // Add and create a new panel with given kind and config, replacing an
  // existing panel with the same tag if needed. Returns the uuid of a newly
  // created panel (which can be used in the future to close it).
  addPanel(args: AddPanelArgs): AddPanelResult {
    const uuid = uuidv4();
    const newPanel = detailsPanelRegistry.get(args.kind).create({
      engine: this.engine,
      uuid,
      panelTag: args.panelTag,
      config: args.config,
    });

    const index = args.panelTag ?
        this.panels.findIndex((panel) => panel.panelTag === args.panelTag) :
        -1;
    if (index === -1) {
      this.panels.push(newPanel);
    } else {
      this.panels[index] = newPanel;
    }

    return {
      uuid,
    };
  }

  closePanelByTag(tag: string) {
    this.panels = this.panels.filter((panel) => panel.panelTag !== tag);
  }

  closePanelById(uuid: string) {
    this.panels = this.panels.filter((panel) => panel.uuid !== uuid);
  }
}
