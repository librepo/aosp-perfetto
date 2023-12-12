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

import {HSLColor} from '../color';
import {makeColorScheme} from '../color_palette';

export const GRAY = makeColorScheme(new HSLColor([0, 0, 62]));
export const DESAT_RED = makeColorScheme(new HSLColor([3, 30, 49]));
export const DARK_GREEN = makeColorScheme(new HSLColor([120, 44, 34]));
export const LIME_GREEN = makeColorScheme(new HSLColor([75, 55, 47]));
export const TRANSPARENT_WHITE =
    makeColorScheme(new HSLColor([0, 1, 97], 0.55));
export const ORANGE = makeColorScheme(new HSLColor([36, 100, 50]));
export const INDIGO = makeColorScheme(new HSLColor([231, 48, 48]));
