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

export interface MiddleEllipsisAttrs {
  text: string;
}

/**
 * Split the string roughly down the middle.
 *
 * We rely on abusing `direction: rtl` on the LHS text to get it to clip
 * correctly on the left, but a side effect of this is that leading whitespace
 * is not rendered for some reason (at least on Chrome). Therefore, we make sure
 * to move any leading whitespace on the RHS over to the LHS instead.
 */
function splitText(text: string): [string, string] {
  // Find the middle of the text, biasing towards the left as the right segment
  // will have the first few chars of the text eaten up by the ellipsis.
  let leftChars = Math.max(0, Math.ceil(text.length / 2) - 3);
  while (leftChars < text.length && text.at(leftChars) === ' ') {
    ++leftChars;
  }
  const left = text.substring(0, leftChars);
  const right = text.substring(leftChars);
  return [left, right];
}

function replaceTrailingSpacesWithNbsp(input: string): string {
  return input.replace(/\s+$/g, '\u00A0');
}

/**
 * Puts ellipsis in the middle of a long string, rather than putting it at
 * either end, for occasions where the start and end of the text are more
 * important than the middle.
 */
export class MiddleEllipsis implements m.ClassComponent<MiddleEllipsisAttrs> {
  view({attrs, children}: m.Vnode<MiddleEllipsisAttrs>): m.Children {
    const [left, right] = splitText(attrs.text);
    return m(
      '.pf-middle-ellipsis',
      m('span.pf-middle-ellipsis-left', replaceTrailingSpacesWithNbsp(left)),
      m('span.pf-middle-ellipsis-right', right),
      children,
    );
  }
}
