import {Args, ArgsTree} from '../frontend/globals';

export function parseArgs(args: Args): ArgsTree|undefined {
  const result = new Map<string, ArgsTree>();
  try {
    for (const [key, value] of args) {
      if (typeof value === 'string') {
        fillObject(result, key.split('.'), value);
      }
    }
  } catch {
    // If caught an error, return nothing
    return;
  }
  return result;
}

function getOrCreateSubmap(
    object: Map<string, ArgsTree>, key: string): Map<string, ArgsTree> {
  let value = object.get(key);
  if (value !== undefined && value instanceof Map) {
    return value;
  } else if (value !== undefined) {
    // There is a value, but it's not a map - something wrong with the key set
    throw new Error('inconsistent keys');
  }

  value = new Map<string, ArgsTree>();
  object.set(key, value);
  return value;
}

function getOrCreateArray(
    object: Map<string, ArgsTree>, key: string): ArgsTree[] {
  let value = object.get(key);
  if (value !== undefined && Array.isArray(value)) {
    return value;
  } else if (value !== undefined) {
    // There is a value, but it's not an array - something wrong with the key
    // set
    throw new Error('inconsistent keys');
  }

  value = [];
  object.set(key, value);
  return value;
}

function getOrCreateMap(
    array: ArgsTree[], index: number): Map<string, ArgsTree> {
  let value = array[index];
  if (value !== undefined && value instanceof Map) {
    return value;
  } else if (value !== undefined) {
    // There is a value, but it's not a map - something wrong with the key set
    throw new Error('inconsistent keys');
  }

  value = new Map<string, ArgsTree>();
  array[index] = value;
  return value;
}

function fillObject(
    object: Map<string, ArgsTree>, path: string[], value: string) {
  let current = object;
  for (let i = 0; i < path.length - 1; i++) {
    const [part, index] = parsePathSegment(path[i]);
    if (index !== undefined) {
      const array = getOrCreateArray(current, part);
      current = getOrCreateMap(array, index);
    } else {
      current = getOrCreateSubmap(current, part);
    }
  }

  const [part, index] = parsePathSegment(path[path.length - 1]);
  if (index !== undefined) {
    const array = getOrCreateArray(current, part);
    array[index] = value;
  } else {
    current.set(part, value);
  }
}

function parsePathSegment(segment: string): [string, number?] {
  if (!segment.endsWith(']')) {
    return [segment, undefined];
  }

  const indexStart = segment.indexOf('[');
  const indexString = segment.substring(indexStart + 1, segment.length - 1);
  return [segment.substring(0, indexStart), Math.floor(Number(indexString))];
}