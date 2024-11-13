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

import {impls, query, schema} from './event_set_lite';
import {LONG, NUM, STR} from './query_result';

test('query', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM},
  };

  expect(query(eventSet)).toEqual('select id from (slice)');
});

test('query.filter', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM},
    filter: {
      col: 'id',
      eq: 123,
    },
  };

  expect(query(eventSet)).toEqual('select id from (slice) where id = 123');
});

test('query.filter in', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM},
    filter: {
      col: 'id',
      in: [123, 456],
    },
  };

  expect(query(eventSet)).toEqual(
    'select id from (slice) where id in (123,456)',
  );
});

test('union', () => {
  const eventSet = {
    union: [
      {
        src: 'slice',
        schema: {id: NUM},
        filter: {
          col: 'id',
          eq: 123,
        },
      },
      {
        src: 'slice',
        schema: {id: NUM},
        filter: {
          col: 'id',
          eq: 456,
        },
      },
    ],
  };

  expect(query(eventSet)).toEqual(
    'select id from (slice) where id = 123 union all select id from (slice) where id = 456',
  );
});

test('impls', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM, ts: LONG},
  };
  expect(impls(eventSet, {id: NUM})).toBe(true);
  expect(impls(eventSet, {id: NUM, ts: LONG})).toBe(true);
  expect(impls(eventSet, {id: NUM, ts: LONG, name: STR})).toBe(false);
  expect(impls(eventSet, {id: LONG})).toBe(false);
});

test('schema', () => {
  expect(
    schema({
      src: 'slice',
      schema: {id: NUM, ts: LONG},
    }),
  ).toMatchObject({id: NUM, ts: LONG});
});

test('schema(union)', () => {
  expect(
    schema({
      union: [
        {
          src: 'slice',
          schema: {id: NUM},
        },
        {
          src: 'slice',
          schema: {ts: NUM},
        },
      ],
    }),
  ).toMatchObject({});
});

test('schema(union) 2', () => {
  expect(
    schema({
      union: [
        {
          src: 'slice',
          schema: {id: NUM},
        },
        {
          src: 'slice',
          schema: {id: LONG},
        },
      ],
    }),
  ).toMatchObject({});
});

test('schema(union) 3', () => {
  expect(
    schema({
      union: [
        {
          src: 'slice',
          schema: {id: NUM, foo: NUM},
        },
        {
          src: 'slice',
          schema: {id: NUM, bar: NUM},
        },
      ],
    }),
  ).toMatchObject({id: NUM});
});
