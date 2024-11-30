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
import {TARGET_PLATFORMS, TargetPlatformId} from './target_platform';

// The schema for the root object that holds the whole state of the record
// plugin.
export const RECORD_PLUGIN_SCHEMA = z.object({
  // Holds the state of the CUSTOM_PAGE subpages (e.g., "Target selection").
  // Subpages handle the se/serialization of their own sub-state.
  customPages: z
    .record(
      z.string(), // key: the RecordSubpage.id.
      z.unknown(), // value: the result of RecordSubpage.serialize()
    )
    .default({}),

  // Holds the state of the PROBES_PAGE subpates (e.g., Memory).

  probes: z
    .record(
      z.string(), // key: the RecordProbe.id (it's globally unique).
      z.object({
        settings: z
          .record(
            z.string(), // key: the key in the RecordProbe.settings map.
            z.unknown(), // value: The result of ProbeSetting.serialize().
          )
          .default({}),
      }),
    )
    .default({}),
});

export type RecordPluginSchema = z.infer<typeof RECORD_PLUGIN_SCHEMA>;
export type ProbesSchema = z.infer<typeof RECORD_PLUGIN_SCHEMA.shape.probes>;

export const TARGET_SCHEMA = z.object({
  platformId: z
    .enum(TARGET_PLATFORMS.map((p) => p.id) as [TargetPlatformId])
    .optional(),
  transportId: z.string().optional(),
  targetId: z.string().optional(),
});

export type TargetSchema = z.infer<typeof TARGET_SCHEMA>;

export const BUFFER_SCHEMA = z.object({
  mode: z
    .enum(['STOP_WHEN_FULL', 'RING_BUFFER', 'LONG_TRACE'])
    .catch('STOP_WHEN_FULL'),
  bufSizeKb: z.number().catch(64 * 1024),
  durationMs: z.number().catch(10_000),
});

export type BufferSchema = z.infer<typeof BUFFER_SCHEMA>;
