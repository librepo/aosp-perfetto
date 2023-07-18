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

export interface FuzzySegment {
  matching: boolean;
  value: string;
}

export interface FuzzyResult<T> {
  item: T;
  segments: FuzzySegment[];
}

export type KeyLookup<T> = (x: T) => string;

export class FuzzyFinder<T> {
  private items: T[];
  private keyLookup: KeyLookup<T>;

  constructor(items: ArrayLike<T>, keyLookup: KeyLookup<T>) {
    this.items = Array.from(items);
    this.keyLookup = keyLookup;
  }

  find(searchTerm: string): FuzzyResult<T>[] {
    // searchTerm matches name if (ignoring case) all characters from
    // searchTerm appear in name in the same order although not necessarily
    // contiguously.
    const escape = (c: string) => c.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
    const regex =
        Array.from(searchTerm).map(escape).map((s) => `(${s})`).join('(.*?)');
    const re = new RegExp(`(.*)${regex}(.*)`, 'i');

    // Filter the commands based on the regex and output a list of commands with
    // match information included.
    return this.items.reduce((filtered: FuzzyResult<T>[], item) => {
      const key = this.keyLookup(item);
      const result = key.match(re);
      if (result) {
        // Ignore the first match - we only care about the captures.
        result.shift();

        // Only odd numbered captures match.
        const segments =
            result
                .map((value, index) => {
                  const matching = index % 2 === 1;
                  return {matching, value};
                })
                .filter(({value}) => value != '')
                .reduce((combined: FuzzySegment[], {matching, value}) => {
                  const lastEntry = combined[combined.length - 1];

                  if (lastEntry && lastEntry.matching === matching) {
                    lastEntry.value += value;
                  } else {
                    combined.push({matching, value});
                  }

                  return combined;
                }, []);

        const r: FuzzyResult<T> = {item, segments};
        return filtered.concat(r);
      } else {
        // No match, don't add this command to the list.
        return filtered;
      }
    }, []);
  }
}
