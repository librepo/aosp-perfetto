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

import m from 'mithril';

import {Duration, duration} from '../base/time';
import {TimestampFormat, timestampFormat} from '../common/timestamp_format';

interface DurationWidgetAttrs {
  dur: duration;
}

export class DurationWidget implements m.ClassComponent<DurationWidgetAttrs> {
  view(vnode: m.Vnode<DurationWidgetAttrs>) {
    return renderTimestamp(vnode.attrs.dur);
  }
}

function renderTimestamp(dur: duration): m.Children {
  const fmt = timestampFormat();
  switch (fmt) {
    case TimestampFormat.UTC:
    case TimestampFormat.Timecode:
      return Duration.format(dur);
    case TimestampFormat.Raw:
      return dur.toString();
    case TimestampFormat.RawLocale:
      return dur.toLocaleString();
    case TimestampFormat.Seconds:
      return Duration.formatSeconds(dur);
    default:
      const x: never = fmt;
      throw new Error(`Invalid format ${x}`);
  }
}
