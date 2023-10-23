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

// Take a value and the smallest human-friendly value greater than it.
// Human-friendly is defined as quarters of powers of tens (e.g. 7.5K,
// 10K, 12.5K). Useful when e.g. computing the scale of the graph.
export function roundUpToHumanReadableScale(value: number): number {
  const exp = Math.ceil(Math.log10(Math.max(value, 1)));
  const pow10 = Math.pow(10, exp);
  return Math.ceil(value / (pow10 / 4)) * (pow10 / 4);
}

export function formatToHumanReadable(value: number): string {
  const kUnits = ['', 'K', 'M', 'G', 'T', 'E'];
  const exp = Math.floor(Math.log10(Math.max(value, 1)));
  const unitGroup = Math.floor(exp / 3);
  // Format the value to have at most 3 significant digits, including removing
  // unneccessary trailing zeros.
  const formatValue = (value: number) =>
      parseFloat(value.toPrecision(3)).toString();
  return `${formatValue(value / Math.pow(10, unitGroup * 3))}${
      kUnits[unitGroup]}`;
}
