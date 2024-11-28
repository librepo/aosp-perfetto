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

import {z} from 'zod';
import m from 'mithril';
import {TargetPlatformId} from '../target_platform';
import {TraceConfigBuilder} from './trace_config_builder';

export interface RecordConfigSection {
  readonly id: string;
  readonly icon: string;
  readonly title: string;
  readonly subtitle: string;
  probes: RecordingConfigProbe[];
}

export interface RecordingConfigProbe {
  /**
   * lower_with_under id. Keep stable, is used for serialization.
   * This id must be globally unique (not just per-section).
   */
  readonly id: string;

  /** Human readable name. */
  readonly title: string;

  /** (optional) decription. */
  readonly description?: string;

  /** (optional) file name of a .png file under assets/. */
  readonly image?: string;

  /** (optional) Link to documentation (e.g. 'https://docs.perfetto.dev/...') */
  readonly docsLink?: string;

  /** (optional). If specified restricts the probe to the given platorms. */
  readonly supportedPlatforms?: TargetPlatformId[];

  /** (optional): a list of settings for the probe (e.g. polling interval). */
  readonly settings?: ReadonlyArray<ProbeSetting>;

  /** The function that is invoked to build the TraceConfig object. */
  readonly genConfig: (cfg: TraceConfigBuilder) => void;
}

/**
 * Realistically you don't want to implment this interface yourself but use one
 * of the pre-made widgets under ./record/widgets/, e.g., pollIntervalSlider().
 */
export interface ProbeSetting {
  /**
   * lower_with_under. This needs to be unique only within a probe, as it is
   * implicitly scoped to the probe id.
   */
  readonly id: string;

  /** The Zod serialization schema to save/restore configs. */
  readonly schema: z.ZodTypeAny;

  /**
   * A function that renderers the toggles for the setting and load/saves the
   * state in the passed probeState object.
   */
  readonly render: (probeState: object) => m.Children;
}
