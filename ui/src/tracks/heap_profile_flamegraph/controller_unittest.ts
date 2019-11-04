import {CallsiteInfo} from '../../frontend/globals';

import {mergeCallsites} from './controller';

test('mergingCallsitesInHeapProfileFlamegraph', () => {
  const data: CallsiteInfo[] = [
    {hash: 1, parentHash: -1, name: 'A', depth: 0, totalSize: 60},
    {hash: 2, parentHash: -1, name: 'B', depth: 0, totalSize: 40},
    {hash: 3, parentHash: 1, name: 'A3', depth: 1, totalSize: 25},
    {hash: 4, parentHash: 1, name: 'A4', depth: 1, totalSize: 15},
    {hash: 5, parentHash: 1, name: 'A5', depth: 1, totalSize: 10},
    {hash: 6, parentHash: 1, name: 'A6', depth: 1, totalSize: 10},
    {hash: 7, parentHash: 2, name: 'B7', depth: 1, totalSize: 30},
    {hash: 8, parentHash: 2, name: 'B8', depth: 1, totalSize: 10},
    {hash: 9, parentHash: 3, name: 'A39', depth: 2, totalSize: 20},
    {hash: 10, parentHash: 4, name: 'A410', depth: 2, totalSize: 10},
    {hash: 11, parentHash: 4, name: 'A411', depth: 2, totalSize: 3},
    {hash: 12, parentHash: 4, name: 'A412', depth: 2, totalSize: 2},
    {hash: 13, parentHash: 5, name: 'A513', depth: 2, totalSize: 5},
    {hash: 14, parentHash: 5, name: 'A514', depth: 2, totalSize: 5},
    {hash: 15, parentHash: 7, name: 'A715', depth: 2, totalSize: 10},
    {hash: 16, parentHash: 7, name: 'A716', depth: 2, totalSize: 5},
    {hash: 17, parentHash: 7, name: 'A717', depth: 2, totalSize: 5},
    {hash: 18, parentHash: 7, name: 'A718', depth: 2, totalSize: 5},
    {hash: 19, parentHash: 9, name: 'A919', depth: 3, totalSize: 10},
    {hash: 20, parentHash: 17, name: 'A1720', depth: 3, totalSize: 2},
  ];

  const expectedData: CallsiteInfo[] = [
    {hash: 1, parentHash: -1, name: 'A', depth: 0, totalSize: 60},
    {hash: 2, parentHash: -1, name: 'B', depth: 0, totalSize: 40},
    {hash: 3, parentHash: 1, name: 'A3', depth: 1, totalSize: 25},
    {hash: 4, parentHash: 1, name: 'A4', depth: 1, totalSize: 35},
    {hash: 7, parentHash: 2, name: 'B7', depth: 1, totalSize: 30},
    {hash: 8, parentHash: 2, name: 'B8', depth: 1, totalSize: 10},
    {hash: 9, parentHash: 3, name: 'A39', depth: 2, totalSize: 20},
    {hash: 10, parentHash: 4, name: 'A410', depth: 2, totalSize: 25},
    {hash: 15, parentHash: 7, name: 'A715', depth: 2, totalSize: 25},
    {hash: 19, parentHash: 9, name: 'A919', depth: 3, totalSize: 10},
    {hash: 20, parentHash: 15, name: 'A1720', depth: 3, totalSize: 2},
  ];

  const actualData = mergeCallsites(data, 100, 15);
  expect(actualData).toEqual(expectedData);
});

test('mergingCallsitesSmallNoMerge', () => {
  const data: CallsiteInfo[] = [
    {hash: 1, parentHash: -1, name: 'A', depth: 0, totalSize: 20},
    {hash: 2, parentHash: -1, name: 'B', depth: 0, totalSize: 10},
    {hash: 3, parentHash: 1, name: 'A3', depth: 1, totalSize: 15},
    {hash: 4, parentHash: 1, name: 'A4', depth: 1, totalSize: 5},
    {hash: 5, parentHash: 2, name: 'B5', depth: 1, totalSize: 10},
    {hash: 6, parentHash: 3, name: 'A36', depth: 2, totalSize: 10},
    {hash: 7, parentHash: 3, name: 'A37', depth: 2, totalSize: 5},
    {hash: 8, parentHash: 5, name: 'B58', depth: 2, totalSize: 4},
    {hash: 9, parentHash: 6, name: 'A369', depth: 3, totalSize: 6},
    {hash: 10, parentHash: 6, name: 'A3610', depth: 3, totalSize: 4},
    {hash: 11, parentHash: 7, name: 'A3611', depth: 3, totalSize: 5},
  ];

  const expectedData: CallsiteInfo[] = [
    {hash: 1, parentHash: -1, name: 'A', depth: 0, totalSize: 20},
    {hash: 2, parentHash: -1, name: 'B', depth: 0, totalSize: 10},
    {hash: 3, parentHash: 1, name: 'A3', depth: 1, totalSize: 15},
    {hash: 4, parentHash: 1, name: 'A4', depth: 1, totalSize: 5},
    {hash: 5, parentHash: 2, name: 'B5', depth: 1, totalSize: 10},
    {hash: 6, parentHash: 3, name: 'A36', depth: 2, totalSize: 10},
    {hash: 7, parentHash: 3, name: 'A37', depth: 2, totalSize: 5},
    {hash: 8, parentHash: 5, name: 'B58', depth: 2, totalSize: 4},
    {hash: 9, parentHash: 6, name: 'A369', depth: 3, totalSize: 6},
    {hash: 10, parentHash: 6, name: 'A3610', depth: 3, totalSize: 4},
    {hash: 11, parentHash: 7, name: 'A3611', depth: 3, totalSize: 5},
  ];

  const actualData = mergeCallsites(data, 100, 15);
  expect(actualData).toEqual(expectedData);
});