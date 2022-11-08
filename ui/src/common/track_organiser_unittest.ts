// Copyright (C) 2022 The Android Open Source Project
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

import {
  Command,
  filter,
  group,
  organise,
  sort,
  take,
  Tree,
} from '../common/track_organiser';

enum PhoneOS {
  Android,
  iOS,
  Symbian,
}

interface Phone {
  os: PhoneOS;
  name: string;
  manufacturer: string;
  widthMm: number;
  heightMm: number;
  releaseYear: number;
}

const Nokia3310: Phone = {
  os: PhoneOS.Symbian,
  name: 'Nokia 3310',
  manufacturer: 'Nokia',
  widthMm: 113,
  heightMm: 48,
  releaseYear: 2000,
};

const iPhone4S: Phone = {
  os: PhoneOS.iOS,
  name: 'iPhone 4S',
  manufacturer: 'Apple',
  widthMm: 58.6,
  heightMm: 115.2,
  releaseYear: 2011,
};

const Nexus5X: Phone = {
  os: PhoneOS.Android,
  name: 'Nexus 5X',
  manufacturer: 'Google',
  widthMm: 147,
  heightMm: 72.6,
  releaseYear: 2015,
};

const Pixel: Phone = {
  os: PhoneOS.Android,
  name: 'Pixel 1',
  manufacturer: 'Google',
  widthMm: 143.8,
  heightMm: 69.5,
  releaseYear: 2016,
};

test('Empty definition produces empty output', () => {
  const result = organise([iPhone4S], []);
  expect(result).toEqual([]);
});

test('The initial selection is the input', () => {
  const result = organise([Nokia3310], [
    take(),
  ]);
  expect(result).toEqual([Nokia3310]);
});

test('Input order is retained', () => {
  const result = organise([Nokia3310, iPhone4S], [
    take(),
  ]);
  expect(result).toEqual([Nokia3310, iPhone4S]);
});

test('Can filter selection', () => {
  console.log('You can filter the selection on predicates:');
  const result = organise([Nokia3310, iPhone4S, Nexus5X, Pixel], [
    filter((phone) => phone.manufacturer == 'Google'),
    take(),
  ]);
  expect(result).toEqual([Nexus5X, Pixel]);
});

test('Input order is retained', () => {
  console.log('As well as sorting:');
  const result = organise([Nokia3310, iPhone4S, Nexus5X, Pixel], [
    sort((phone) => -phone.releaseYear),
    take(),
  ]);
  expect(result).toEqual([Pixel, Nexus5X, iPhone4S, Nokia3310]);
});

test('Sorting is stable', () => {
  const result = organise([Nokia3310, iPhone4S, Nexus5X, Pixel], [
    // We sort by releaseYear desc
    sort((phone) => -phone.releaseYear),
    // Then by manufacturer
    sort((phone) => phone.manufacturer),
    take(),
  ]);
  // So for each manufacturer is alphabetical order we get the phones
  // by descending release year.
  expect(result).toEqual([iPhone4S, Pixel, Nexus5X, Nokia3310]);
});

test('Things can only be taken once', () => {
  const result = organise([Nokia3310, iPhone4S, Nexus5X, Pixel], [[
                            take(),
                            take(),
                          ]]);
  expect(result).toEqual([Nokia3310, iPhone4S, Nexus5X, Pixel]);
});

test('Commands run top to bottom', () => {
  const result = organise([Nokia3310, iPhone4S, Nexus5X, Pixel], [[
                            sort((phone) => -phone.releaseYear),
                            sort((phone) => phone.widthMm * phone.heightMm),
                            take(),
                          ]]);
  expect(result).toEqual([Nokia3310, iPhone4S, Pixel, Nexus5X]);
});

// Below is a more involved example.
// Uncomment the next line to run it:

interface Track {
  upid?: number;
  utid?: number;
  pid?: number;
  cpu?: number;
  kind?: string;
  name?: string;
}

test('Large organiser example', () => {
  const tracks: Track[] = [
    {kind: 'counter', name: 'Total Mem'},
    {kind: 'counter', upid: 42, name: 'Actual timeline'},
    {cpu: 3, kind: 'sched'},
    {kind: 'counter', upid: 101, name: 'Expected timeline'},
    {cpu: 3, kind: 'freq'},
    {kind: 'counter', upid: 101, name: 'Actual timeline'},
    {cpu: 2, kind: 'sched'},
    {cpu: 2, kind: 'freq'},
    {cpu: 1, kind: 'sched'},
    {cpu: 1, kind: 'freq'},
    {kind: 'slice', upid: 42, utid: 43, name: 'Render thread'},
    {kind: 'slice', upid: 42, utid: 42, name: 'Main thread'},
  ];

  // This is the sort order we want:
  // Sched (sorted by cpu)
  // Freq (sorted by cpu)
  // Global counters
  // For each process: (sorted by upid)
  //    Counters
  //    Async slices
  //    For each thread: (sorted by tid)
  //      thread_state
  //      slices

  const commands: Tree<Command<Track>> = [
    [
      filter((t) => t.upid === undefined),
      sort((t) => t.cpu),
      [
        filter((t) => t.kind === 'sched'),
        take(),
      ],
      [
        filter((t) => t.kind === 'freq'),
        take(),
      ],
      take(),
    ],
    [
      sort((t) => t.utid),
      group((t) => t.upid),
      [
        filter((t) => t.utid === undefined),
        take(),
      ],
      [
        group((t) => t.utid),
        take(),
      ],
    ],
  ];

  const result = organise(tracks, commands);
  expect(result).toEqual([]);
});
