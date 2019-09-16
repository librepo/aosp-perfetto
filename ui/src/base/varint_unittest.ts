import {encodeVarInt} from './varint';

test('PositiveVarIntEncode', () => {
  expect(encodeVarInt(300)).toEqual(new Uint8Array([0xAC, 0x02]));
  expect(encodeVarInt(0)).toEqual(new Uint8Array([0x0]));
  expect(encodeVarInt(1)).toEqual(new Uint8Array([0x1]));
  expect(encodeVarInt(127)).toEqual(new Uint8Array([0x7F]));
  expect(encodeVarInt(16384)).toEqual(new Uint8Array([0x80, 0x80, 0x01]));
});