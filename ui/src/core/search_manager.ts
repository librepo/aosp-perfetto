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

import {CurrentSearchResults} from '../common/search_data';

// TODO(primiano): this class should inherit all the (cleaned) business logic
// of search_controllers.ts. Right now I'm not touching much because I know
// altimin@ is doing something around search_controller. I need this just to
// break a dependency cycle between globals and search_overview_track.ts.

export class SearchManager {
  currentSearchResults: CurrentSearchResults = {
    eventIds: new Float64Array(0),
    tses: new BigInt64Array(0),
    utids: new Float64Array(0),
    trackUris: [],
    sources: [],
    totalResults: 0,
  };
}
