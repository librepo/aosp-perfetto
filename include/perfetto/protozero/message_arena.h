/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PROTOZERO_MESSAGE_ARENA_H_
#define INCLUDE_PERFETTO_PROTOZERO_MESSAGE_ARENA_H_

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include <list>
#include <string>
#include <type_traits>

#include "perfetto/base/export.h"
#include "perfetto/base/logging.h"

namespace protozero {

class Message;

// This is a very simple object allocator of protozero::Message objects. It
// first allocates objects on the stack and falls back on the heap when messages
// are nested too deeply.
// This is used by message.h to handle the storage for root-level messages
// (as opposted to nested sub-messages).
class PERFETTO_EXPORT MessageArena {
 public:
  // This is sizeof(message). A static_assert in message.cc ensures it stays in
  // sync. We can't just put sizeof(Message) here because that would create a
  // circular dependency between message.h and message_arena.h.
  static constexpr size_t kMessageSize = 48;

  MessageArena();
  ~MessageArena();

  // Strictly no copies or moves as this is used to hand out pointers.
  MessageArena(const MessageArena&) = delete;
  MessageArena& operator=(const MessageArena&) = delete;
  MessageArena(MessageArena&&) = delete;
  MessageArena& operator=(MessageArena&&) = delete;

  Message* Push();
  void Pop();
  Message* at(size_t pos);

  size_t size() const {
    PERFETTO_DCHECK(!blocks_.empty());
    return (blocks_.size() - 1) * Block::kCapacity + blocks_.back().entries;
  }

 private:
  struct Block {
    static constexpr size_t kCapacity = 16;
    static constexpr size_t kCapacityBytes = kCapacity * kMessageSize;

    Block();

    alignas(16) uint8_t storage[kCapacityBytes];
    uint32_t entries = 0;  // # Message entries used (<= kCapacity).
  };

  std::list<Block> blocks_;
};

}  // namespace protozero

#endif  // INCLUDE_PERFETTO_PROTOZERO_MESSAGE_ARENA_H_
