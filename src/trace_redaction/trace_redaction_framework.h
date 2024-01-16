/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SRC_TRACE_REDACTION_FRAMEWORK_H_
#define SRC_TRACE_REDACTION_FRAMEWORK_H_

#include <string>
#include <vector>

#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

// Multiple packages can share the same name. This is common when a device has
// multiple users. When this happens, each index shares the 5 least significant
// digits.
struct Uid {
  constexpr Uid() : uid_(0) {}
  constexpr explicit Uid(uint64_t uid) : uid_(uid % 1000000) {}
  const uint64_t uid_;
};

constexpr bool operator==(const Uid& left, const Uid& right) {
  return left.uid_ == right.uid_;
}

constexpr bool operator==(const Uid& left, uint64_t right) {
  return left == Uid(right);
}

constexpr bool operator==(uint64_t left, const Uid& right) {
  return Uid(left) == right;
}

constexpr bool operator!=(const Uid& left, const Uid& right) {
  return left.uid_ != right.uid_;
}

constexpr bool operator!=(const Uid& left, uint64_t right) {
  return left != Uid(right);
}

constexpr bool operator!=(uint64_t left, const Uid& right) {
  return Uid(left) != right;
}

// Primitives should be stateless. All state should be stored in the context.
// Primitives should depend on data in the context, not the origin of the data.
// This allows primitives to be swapped out or work together to populate data
// needed by another primitive.
//
// For this to work, primitives are divided into three types:
//
//  `CollectPrimitive` :  Reads data from trace packets and saves low-level data
//                        in the context.
//
//  `BuildPrimitive` :    Reads low-level data from the context and builds
//                        high-level (read-optimized) data structures.
//
//  `TransformPrimitive`: Reads high-level data from the context and modifies
//                        trace packets.
class Context {
 public:
  // The package that should not be redacted. This must be populated before
  // running any primitives.
  std::string package_name;

  // The package list maps a package name to a uid. It is possible for multiple
  // package names to map to the same uid, for example:
  //
  //    packages {
  //      name: "com.google.android.gms"
  //      uid: 10113
  //      debuggable: false
  //      profileable_from_shell: false
  //      version_code: 235013038
  //    }
  //    packages {
  //      name: "com.google.android.gsf"
  //      uid: 10113
  //      debuggable: false
  //      profileable_from_shell: false
  //      version_code: 34
  //    }
  //
  // The process tree maps processes to packages via the uid value. However
  // multiple processes can map to the same uid, only differed by some multiple
  // of 100000, for example:
  //
  //    processes {
  //      pid: 18176
  //      ppid: 904
  //      cmdline: "com.google.android.gms.persistent"
  //      uid: 10113
  //    }
  //    processes {
  //      pid: 21388
  //      ppid: 904
  //      cmdline: "com.google.android.gms.persistent"
  //      uid: 1010113
  //    }
  std::optional<Uid> package_uid;
};

// Sometimes CollectPrimitive can stop early (e.g. once a package uid has been
// found, there is no need to keep looking). This means a collector has three
// possible return states:
//
//  1. Error - Stop the redactor.
//  2. Success - Keep passing packets to the primitive.
//  3. Retire - Stop passing packet to the primitive. Keep running the redactor.
//
//  To do this, base::ErrStatus() handles case 1. kContine handles case 2. kStop
//  handles case 3.
enum class Collecting : bool { kStop = false, kContinue = true };

// Responsible for extracting low-level data from the trace and storing it in
// the context.
class CollectPrimitive {
 public:
  virtual ~CollectPrimitive();

  // Processes a packet and writes low-level data to the context. Returns
  // kContinue if the primitive wants more data (i.e. next packet).
  virtual base::StatusOr<Collecting> Collect(
      const protos::pbzero::TracePacket::Decoder& packet,
      Context* context) const = 0;
};

// Responsible for converting low-level data from the context and storing it in
// the context (high-level data).
class BuildPrimitive {
 public:
  virtual ~BuildPrimitive();

  // Reads low-level data from the context and writes high-level data to the
  // context.
  virtual base::Status Build(Context* context) const = 0;
};

// Responsible for modifying trace packets using data from the context.
class TransformPrimitive {
 public:
  virtual ~TransformPrimitive();

  // Modifies a packet using data from the context.
  virtual base::Status Transform(const Context& context,
                                 std::string* packet) const = 0;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FRAMEWORK_H_
