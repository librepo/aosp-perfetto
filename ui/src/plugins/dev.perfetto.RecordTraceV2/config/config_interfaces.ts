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
import {TargetPlatformId} from '../target_platform';
import {TraceConfigBuilder} from './trace_config_builder';

/**
 * A section of the Record Config. This is effectively a collection a probes.
 * Each section maps to a menu entry in the left sidebar of the recording page.
 */
export interface RecordConfigSection {
  /** A unique string. This becomes the subpage in the fragment #!/record/xxx */
  readonly id: string;

  /** The name of the material-design icon that is displayed on the sidebar. */
  readonly icon: string;

  /** The main text displayed in the left sidebar. */
  readonly title: string;

  /** The subtitle displayed when hovering over the entry of the sidebar. */
  readonly subtitle: string;

  /** The list of probes (togglable entries) for this section. */
  readonly probes: ReadonlyArray<RecordConfigProbe>;
}

export interface RecordConfigProbe {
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
  readonly settings?: {[key: string]: ProbeSettingWidget};

  /**
   * (optional): a list of probe IDs that will be force-enabled if this probe is
   * also enabled.
   */
  readonly dependencies ?: string[];

  // The two functions below define how to save/restore the state of the data
  // source (its overall enabled state and the various settings) from the trace
  // config. For cases of simple data sources that have no settings and just
  // and enabled/disabled state do the following:
  // {
  //   title: 'My Probe',
  //   ...bindToSimpleDataSource('data_source_name'),
  // }

  /** Serialize the state of the probe into the passed trace config. */
  readonly save: (tc: TraceConfigBuilder) => void;

  /** Returns true if the probe is enabled (toggled) false otherwise. */
  readonly load: (tc: TraceConfigBuilder) => boolean;
}

/**
 * The interface that a probe setting must implement to display a renderable
 * widget. The widget is supposed to maintain its own state and make it
 * accessible to the save/load methods above.
 * Realistically you don't want to implment this interface yourself but use one
 * of the pre-made widgets under ./config/widgets/, e.g., Slider().
 */
export interface ProbeSettingWidget {
  readonly render: () => m.Children;
}

/**
 * This function can be used to implement the save/load methods for cases where
 * a Probe maps 1:1 with a Perfetto Data Source, and you want to just link the
 * enabled state of the probe to the presence of the data source in the config.
 * @param name The data source name, as it appears in the trace config.
 * @returns The two load/save methods that can be spread-merged into the
 * {@link RecordConfigProbe} interface above.
 */
export function bindToSimpleDataSource(name: string) {
  return {
    save: function (tc: TraceConfigBuilder) {
      tc.addDataSource(name);
    },
    load: function (tc: TraceConfigBuilder): boolean {
      return tc.getDataSource(name) === undefined;
    },
  };
}

export function bindToFtraceEvents(ftraceEvents: string[]) {
  return {
    save: function (tc: TraceConfigBuilder) {
      tc.addFtraceEvents(...ftraceEvents);
    },
    load: function (tc: TraceConfigBuilder): boolean {
      return tc.hasFtraceEvents(ftraceEvents);
    },
  };
}
