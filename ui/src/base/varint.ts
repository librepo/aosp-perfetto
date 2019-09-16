

// Encode only positive numbers in varint
export function encodeVarInt(num: number): Uint8Array {
  if (num === 0) return new Uint8Array([0]);

  const out: number[] = [];
  while (num) {
    out.push(num & 0x7F | 0x80);
    num = num >> 7;
  }
  out[out.length - 1] &= 0x7F;
  const outBuffer = new Uint8Array(out.length);
  outBuffer.set(out);
  return outBuffer;
}