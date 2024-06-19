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

import {MetricHandler} from './metricUtils';
<<<<<<< PATCH SET (60555f Handler for fullTraceJank)
import {pinCujScopedJank} from './pinCujScoped';
import {pinFullTraceJank} from './pinFullTraceJank';
=======
import {pinCujScopedJankInstance} from './pinCujScoped';
>>>>>>> BASE      (f6e5b2 Merge "UI: update prettier & eslint and re-prettify" into ma)

<<<<<<< PATCH SET (60555f Handler for fullTraceJank)
// TODO(b/337774166): Add handlers for the metric name categories here
export const METRIC_HANDLERS: MetricHandler[] = [
  pinCujScopedJank,
  pinFullTraceJank,
];
=======
// TODO: b/337774166 - Add handlers for the metric name categories here
export const METRIC_HANDLERS: MetricHandler[] = [pinCujScopedJankInstance];
>>>>>>> BASE      (f6e5b2 Merge "UI: update prettier & eslint and re-prettify" into ma)
