// Copyright (C) 2020 The Android Open Source Project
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

import {TaskTracker} from './task_tracker';

test('async task', async () => {
  const tracker = new TaskTracker();

  {
    using task = tracker.createTask('Doing foo...');

    expect(tracker.hasPendingTasks()).toBeTruthy();
    expect(tracker.tasks.size).toBe(1);
    for (const task of tracker.tasks) {
      expect(task.message).toBe('Doing foo...');
      expect(task.progressPercent).toBeUndefined();
    }

    // Simulate some async stuff happening...
    await new Promise((resolve) => setTimeout(resolve, 0));

    task.updateProgress(50);
    for (const task of tracker.tasks) {
      expect(task.progressPercent).toBe(50);
    }
  }

  expect(tracker.hasPendingTasks()).toBeFalsy();
  expect(tracker.tasks.size).toBe(0);
});

test('promise-based task', async () => {
  const tracker = new TaskTracker();

  // Simulate some async stuff happening...
  const promise = new Promise((resolve) => setTimeout(resolve, 0));

  tracker.trackPromise(promise, 'Doing foo...');

  expect(tracker.hasPendingTasks()).toBeTruthy();
  expect(tracker.tasks.size).toBe(1);
  for (const task of tracker.tasks) {
    expect(task.message).toBe('Doing foo...');
    expect(task.progressPercent).toBeUndefined();
  }

  await promise;

  expect(tracker.hasPendingTasks()).toBeFalsy();
  expect(tracker.tasks.size).toBe(0);
});
