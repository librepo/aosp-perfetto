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

import {EventSet as es} from './event_set_lite';
import {LONG, NUM, STR} from './query_result';

test('query', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM},
  };

  expect(es.query(eventSet)).toEqual('select id from (slice)');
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

  expect(es.query(eventSet)).toEqual('select id from (slice) where id = 123');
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

  expect(es.query(eventSet)).toEqual(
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

  expect(es.query(eventSet)).toEqual(
    'select id from (slice) where id = 123 union all select id from (slice) where id = 456',
  );
});

test('doesImplement', () => {
  const eventSet = {
    src: 'slice',
    schema: {id: NUM, ts: LONG},
  };
  expect(es.doesImplement(eventSet, {id: NUM})).toBe(true);
  expect(es.doesImplement(eventSet, {id: NUM, ts: LONG})).toBe(true);
  expect(es.doesImplement(eventSet, {id: NUM, ts: LONG, name: STR})).toBe(
    false,
  );
  expect(es.doesImplement(eventSet, {id: LONG})).toBe(false);
});

test('schema', () => {
  expect(
    es.schema({
      src: 'slice',
      schema: {id: NUM, ts: LONG},
    }),
  ).toMatchObject({id: NUM, ts: LONG});
});

test('schema(union)', () => {
  expect(
    es.schema({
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
    es.schema({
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
    es.schema({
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

// TODO(stevegolton): It would be good to support optional columns in the
// schema, i.e. missing columns are defined as NULL. It would also be good to
// support hard-coded column overrides.

// test('schema(union) 4', () => {
//   const eventSet: EventSet = {
//     union: [
//       {
//         src: 'slice',
//         schema: {id: NUM},
//       },
//       {
//         src: 'slice',
//         schema: {id: NUM, bar: NUM},
//       },
//     ],
//   };

//   expect(impls(eventSet, {id: NUM, bar: NUM_NULL})).toBe(true);
//   expect(query(eventSet)).toEqual(
//     'select id, null as bar from (slice) union all select id, bar from (slice)',
//   );
// });

test('optimizing a union event set', () => {
  const eventSet: es.EventSet = {
    union: [
      {
        src: 'slice',
        schema: {},
        filter: {
          col: 'track_id',
          eq: 123,
        },
      },
      {
        src: 'slice',
        schema: {},
        filter: {
          col: 'track_id',
          eq: 456,
        },
      },
    ],
  };

  expect(es.optimize(eventSet)).toEqual({
    src: 'slice',
    schema: {},
    filter: {
      col: 'track_id',
      in: [123, 456],
    },
  });
});

test('optimizing a union event set with different types of filters', () => {
  const eventSet: es.EventSet = {
    union: [
      {
        src: 'slice',
        schema: {},
        filter: {
          col: 'track_id',
          eq: 123,
        },
      },
      {
        src: 'slice',
        schema: {},
        filter: {
          col: 'track_id',
          in: [456, 789],
        },
      },
    ],
  };

  expect(es.optimize(eventSet)).toEqual({
    src: 'slice',
    schema: {},
    filter: {
      col: 'track_id',
      in: [123, 456, 789],
    },
  });
});

test('optimizing a union event set with different schemas', () => {
  const eventSet: es.EventSet = {
    union: [
      {
        src: 'slice',
        schema: {foo: NUM},
      },
      {
        src: 'slice',
        schema: {bar: NUM},
      },
    ],
  };

  expect(es.optimize(eventSet)).toEqual({
    src: 'slice',
    // The resultant schema is the combination of the union's member's schemas,
    // as we know the source is the same as we know we can get all of the 'seen'
    // columns from the source.
    schema: {
      foo: NUM,
      bar: NUM,
    },
  });
});
