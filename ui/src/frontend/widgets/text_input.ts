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

import * as m from 'mithril';

export interface TextInputAttrs {
  [htmlAttrs: string]: any;
}

// For now, this component is just a simple wrapper around an input, which does
// little more than specify a CSS class.
// However, in the future we might want to add more features to this component
// such as an optional icon or button, then the benefit of having this as a
// component would become more apparent.
export class TextInput implements m.ClassComponent<TextInputAttrs> {
  view({attrs}: m.CVnode<TextInputAttrs>) {
    return m('input.pf-text-input', attrs);
  }
}
