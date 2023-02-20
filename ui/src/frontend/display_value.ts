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

function displayValueAsBytes(value: number): string {
  if (value < 1024) return `${value} B`;
  return displayValueAsKibibytes(value / 1024.0);
}

function displayValueAsKibibytes(value: number): string {
  if (value < 1024) return `${value.toPrecision(4)} KiB`;
  return displayValueAsMebibytes(value / 1024.0);
}

function displayValueAsMebibytes(value: number): string {
  if (value < 1024) return `${value.toPrecision(4)} MiB`;
  return displayValueAsGibibytes(value / 1024.0);
}

function displayValueAsGibibytes(value: number): string {
  return `${value.toPrecision(4)} GiB`;
}

function displayValueAsNanoseconds(value: number): string {
  if (value < 1000) {
    return `${value} ns`;
  }
  return displayValueAsMicroseconds(value / 1000.);
}

function displayValueAsMicroseconds(value: number): string {
  if (value < 1000) {
    return `${value.toPrecision(4)} us`;
  }
  return displayValueAsMilliseconds(value / 1000.);
}

function displayValueAsMilliseconds(value: number): string {
  if (value < 1000) {
    return `${value.toPrecision(4)} ms`;
  }
  return displayValueAsSeconds(value / 1000.);
}

function displayValueAsSeconds(value: number): string {
  if (value < 60) {
    return `${value.toPrecision(4)} s`;
  }
  return displayValueAsMinutes(value / 60.);
}

function displayValueAsMinutes(value: number): string {
  if (value < 60) {
    return `${value.toPrecision(3)} mins`;
  }
  return displayValueAsHours(value / 60.);
}

function displayValueAsHours(value: number): string {
  return `${value.toPrecision(3)} hours`;
}

function displayValueAsCount(value: number) {
  return value.toLocaleString();
}

export enum Unit {
  Count,
  Bytes,
  Kibibytes,
  Mebibytes,
  Nanoseconds,
  Microseconds,
  Milliseconds,
  Seconds,
}

export function displayValue(value: number, unit: Unit): string {
  switch (unit) {
    case Unit.Bytes:
      return displayValueAsBytes(value);
    case Unit.Kibibytes:
      return displayValueAsKibibytes(value);
    case Unit.Mebibytes:
      return displayValueAsMebibytes(value);
    case Unit.Nanoseconds:
      return displayValueAsNanoseconds(value);
    case Unit.Microseconds:
      return displayValueAsMicroseconds(value);
    case Unit.Milliseconds:
      return displayValueAsMilliseconds(value);
    case Unit.Seconds:
      return displayValueAsSeconds(value);
  }
  return displayValueAsCount(value);
}
