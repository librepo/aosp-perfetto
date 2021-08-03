// Copyright (C) 2021 The Android Open Source Project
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

const DEFAULT_CHANNEL = 'stable';
const CHANNEL_KEY = 'perfettoUiChannel';

let currentChannel: string|undefined = undefined;
let nextChannel: string|undefined = undefined;

function getCurrentAndNextChannel(): [string, string] {
  if (currentChannel === undefined) {
    currentChannel = localStorage.getItem(CHANNEL_KEY) || DEFAULT_CHANNEL;
  }
  if (nextChannel === undefined) {
    nextChannel = localStorage.getItem(CHANNEL_KEY) || DEFAULT_CHANNEL;
  }
  return [currentChannel, nextChannel];
}

export function channelChanged(): boolean {
  return currentChannel !== nextChannel;
}

export function setChannel(channel: string): void {
  getCurrentAndNextChannel();
  nextChannel = channel;
  localStorage.setItem(CHANNEL_KEY, channel);
}

export function getChannel(): string {
  const [_, nextChannel] = getCurrentAndNextChannel();
  return nextChannel;
}

export function getCurrentChannel(): string {
  const [currentChannel, _] = getCurrentAndNextChannel();
  return currentChannel;
}
