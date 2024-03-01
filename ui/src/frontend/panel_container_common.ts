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

import m from 'mithril';
import {time} from '../base/time';
import {PanelSize} from './panel';
import {SliceRect} from '../public';

export interface Panel {
  kind: 'panel';
  height: number;
  selectable: boolean;
  key: string;
  trackKey?: string;
  trackGroupId?: string;
  render(): m.Children;
  renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize): void;
  getSliceRect?(tStart: time, tDur: time, depth: number): SliceRect|undefined;
}

export interface PanelGroup {
  kind: 'group';
  collapsed: boolean;
  header: Panel;
  childTracks: Panel[];
  trackGroupId: string;
}

export type PanelOrGroup = Panel|PanelGroup;

export interface PanelContainerAttrs {
  panels: PanelOrGroup[];
  doesScroll: boolean;
  kind: 'TRACKS'|'OVERVIEW';
  className?: string;
  panelRef?: string;
  handleAreaSelection?: boolean;
}
