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

import {GroupNode, TrackNode, Workspace} from './workspace';

test('Workspace', () => {
  const fooTrack = new TrackNode('foo', 'Foo');

  const fooGroup = new GroupNode('foo');
  fooGroup.addChildSorted(fooTrack);

  const workspace = new Workspace('Default Workspace');
  workspace.addChildSorted(fooGroup);
});

describe('workspace', () => {
  test('index', () => {
    const workspace = new Workspace('My workspace');
    const track = new TrackNode('foo', 'Foo');
    workspace.appendChild(track);

    expect(workspace.getNodeByUri('foo')).toEqual(track);
  });

  test('getNodeByUri - ', () => {
    const track = new TrackNode('bar', 'Bar');

    const group = new GroupNode('Foo');
    group.appendChild(track);

    // Add group to workspace AFTER adding the track to the group
    const workspace = new Workspace('My workspace');
    workspace.appendChild(group);

    expect(workspace.getNodeByUri('bar')).toBe(track);
  });

  test('nested index lookup', () => {
    const track = new TrackNode('bar', 'Bar');

    const group = new GroupNode('Foo');

    // Add group to workspace before adding the track to the group
    const workspace = new Workspace('My workspace');
    workspace.appendChild(group);
    group.appendChild(track);

    expect(workspace.getNodeByUri('bar')).toBe(track);
  });

  test('nested index lookup', () => {
    const workspace = new Workspace('My workspace');

    const group = new GroupNode('Foo');

    const track = new TrackNode('bar', 'Bar');
    group.appendChild(track);

    // Add group to workspace
    workspace.appendChild(group);
    workspace.removeChild(group);

    expect(workspace.getNodeByUri('bar')).toBe(undefined);
  });
});
