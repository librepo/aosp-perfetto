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

import {ColumnarStorage} from './columnar_storage';

test('ColumnarStorageTest', async () => {
  const cs = new ColumnarStorage({
    name: new Array<string>(),
    age: new Int16Array(),
    bugs: new BigInt64Array(),
  });
  cs.reserve(5);

  cs.append({
    name: 'John',
    age: 32767,
    bugs: 8_000_000_000n,
  });

  cs.append({
    name: 'Jack',
    age: -32768,
    bugs: -5_000_000_000n,
  });

  for (let i = 0; i < 3; i++) {
    let row = cs.nextRow();
    expect(row).toBeDefined();
    expect(row?.name).toEqual('John');
    expect(row?.age).toEqual(32767);
    expect(row?.bugs).toEqual(8000000000n);

    row = cs.nextRow();
    expect(row).toBeDefined();
    expect(row?.name).toEqual('Jack');
    expect(row?.age).toEqual(-32768);
    expect(row?.bugs).toEqual(-5000000000n);

    expect(cs.nextRow()).toBeUndefined();
    expect(cs.nextRow()).toBeUndefined();

    cs.rewindReadCursor();
  }

  // Now add more than what reserved and check the auto-growth.
  for (let i = 0; i < 1000; i++) {
    cs.append({
      name: `Other${i}`,
      age: i,
      bugs: BigInt(i) * 1_000_000_000n,
    });
  }

  cs.rewindReadCursor();
  expect(cs.nextRow()?.name).toEqual('John');
  expect(cs.nextRow()?.name).toEqual('Jack');
  for (let i = 0; i < 1000; i++) {
    const row = cs.nextRow();
    expect(row).toBeDefined();
    expect(row?.name).toEqual(`Other${i}`);
    expect(row?.age).toEqual(i);
    expect(row?.bugs).toEqual(BigInt(i) * 1_000_000_000n);
  }
  expect(cs.nextRow()).toBeUndefined();
  expect(cs.nextRow()).toBeUndefined();
});

test('ColumnarStorageBench', async () => {
  const N = 1_000_000;
  const cs = new ColumnarStorage({
    name: new Array<string>(),
    id: new Uint32Array(),
    ts: new BigInt64Array(),
    dur: new Uint32Array(),
  });

  const names = ['foo', 'bar', 'baz', 'qux'];

  const colStart = performance.now();
  cs.reserve(N);
  for (let i = 0; i < N; i++) {
    cs.append({
      name: names[i % 4],
      id: i,
      ts: BigInt(i) * 1000n,
      dur: i * 200,
    });
  }
  const colDur = performance.now() - colStart;
  const colChecksum = cs.getColumn('id').reduce((a, c) => a + c, 0);

  const rowStart = performance.now();
  const rows = [];
  for (let i = 0; i < N; i++) {
    rows.push({
      name: names[i % 4],
      id: i,
      ts: BigInt(i) * 1000n,
      dur: i * 200,
    });
  }
  const rowDur = performance.now() - rowStart;
  const rowChecksum = rows.reduce((a, r) => a + r.id, 0);

  expect(colChecksum).toEqual(rowChecksum);
  console.log('Column oriented:', colDur);
  console.log('Row oriented:', rowDur);
  console.log('Speedup:', rowDur / colDur);
});
