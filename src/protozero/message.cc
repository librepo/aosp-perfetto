/*
 * Copyright (C) 2017 The Android Open Source Project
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

#include "perfetto/protozero/message.h"

#include <atomic>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/message_handle.h"

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
// The memcpy() for float and double below needs to be adjusted if we want to
// support big endian CPUs. There doesn't seem to be a compelling need today.
#error Unimplemented for big endian archs.
#endif

namespace protozero {

namespace {

#if PERFETTO_DCHECK_IS_ON()
std::atomic<uint32_t> g_generation;
#endif

}  // namespace

// Do NOT put any code in the constructor or use default initialization.
// Use the Reset() method below instead. See the header for the reason why.

// This method is called to initialize both root and nested messages.
void Message::Reset(ScatteredStreamWriter* stream_writer,
                    MessageArena* arena,
                    uint16_t depth) {
// Older versions of libstdcxx don't have is_trivially_constructible.
#if !defined(__GLIBCXX__) || __GLIBCXX__ >= 20170516
  static_assert(std::is_trivially_constructible<Message>::value,
                "Message must be trivially constructible");
#endif

  static_assert(std::is_trivially_destructible<Message>::value,
                "Message must be trivially destructible");
  static_assert(MessageArena::kMessageSize >= sizeof(Message),
                "MessageArena::kMessageSize needs updating");

  stream_writer_ = stream_writer;
  arena_ = arena;
  if (arena_->size() == 0) {  // TODO not sure this is the best
    arena_->Push();
  } else {
    // PERFETTO_CHECK(arena_->size() == 1);
  }
  size_ = 0;
  size_field_ = nullptr;
  size_already_written_ = 0;
  nesting_depth_ = depth;
  finalized_ = false;
#if PERFETTO_DCHECK_IS_ON()
  handle_ = nullptr;
  generation_ = g_generation.fetch_add(1, std::memory_order_relaxed);
#endif
}

void Message::AppendString(uint32_t field_id, const char* str) {
  AppendBytes(field_id, str, strlen(str));
}

void Message::AppendBytes(uint32_t field_id, const void* src, size_t size) {
  MaybeEndNestedMessage();

  PERFETTO_DCHECK(size < proto_utils::kMaxMessageLength);
  // Write the proto preamble (field id, type and length of the field).
  uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
  uint8_t* pos = buffer;
  pos = proto_utils::WriteVarInt(proto_utils::MakeTagLengthDelimited(field_id),
                                 pos);
  pos = proto_utils::WriteVarInt(static_cast<uint32_t>(size), pos);
  WriteToStream(buffer, pos);

  const uint8_t* src_u8 = reinterpret_cast<const uint8_t*>(src);
  WriteToStream(src_u8, src_u8 + size);
}

size_t Message::AppendScatteredBytes(uint32_t field_id,
                                     ContiguousMemoryRange* ranges,
                                     size_t num_ranges) {
  size_t size = 0;
  for (size_t i = 0; i < num_ranges; ++i) {
    size += ranges[i].size();
  }

  PERFETTO_DCHECK(size < proto_utils::kMaxMessageLength);

  uint8_t buffer[proto_utils::kMaxSimpleFieldEncodedSize];
  uint8_t* pos = buffer;
  pos = proto_utils::WriteVarInt(proto_utils::MakeTagLengthDelimited(field_id),
                                 pos);
  pos = proto_utils::WriteVarInt(static_cast<uint32_t>(size), pos);
  WriteToStream(buffer, pos);

  for (size_t i = 0; i < num_ranges; ++i) {
    auto& range = ranges[i];
    WriteToStream(range.begin, range.end);
  }

  return size;
}

uint32_t Message::Finalize() {
  if (finalized_)
    return size_;

  MaybeEndNestedMessage();

  PERFETTO_DCHECK(nesting_depth_ + 1 == arena_->size());

  // Write the length of the nested message a posteriori, using a leading-zero
  // redundant varint encoding.
  if (size_field_) {
    PERFETTO_DCHECK(!finalized_);
    PERFETTO_DCHECK(size_ < proto_utils::kMaxMessageLength);
    PERFETTO_DCHECK(size_ >= size_already_written_);
    proto_utils::WriteRedundantVarInt(size_ - size_already_written_,
                                      size_field_);
    size_field_ = nullptr;
  }

  finalized_ = true;
#if PERFETTO_DCHECK_IS_ON()
  if (handle_)
    handle_->reset_message();
#endif

  return size_;
}

Message* Message::BeginNestedMessageInternal(uint32_t field_id) {
  MaybeEndNestedMessage();

  // Write the proto preamble for the nested message.
  uint8_t data[proto_utils::kMaxTagEncodedSize];
  uint8_t* data_end = proto_utils::WriteVarInt(
      proto_utils::MakeTagLengthDelimited(field_id), data);
  WriteToStream(data, data_end);

  PERFETTO_DCHECK(arena_->size() == nesting_depth_ + 1);
  Message* message = arena_->Push();
  message->Reset(stream_writer_, arena_, nesting_depth_ + 1);

  // The length of the nested message cannot be known upfront. So right now
  // just reserve the bytes to encode the size after the nested message is done.
  message->set_size_field(
      stream_writer_->ReserveBytes(proto_utils::kMessageLengthFieldSize));
  size_ += proto_utils::kMessageLengthFieldSize;

  // PERFETTO_DLOG("BeginNested, depth=%u, arena=%zu, %p vs %p", nesting_depth_,
  // arena_->size(),
  // static_cast<void*>(message),static_cast<void*>(nested_message())); // DNS
  PERFETTO_DCHECK(message == nested_message());
  return message;
}

void Message::EndNestedMessage() {
  size_ += nested_message()->Finalize();
  PERFETTO_DCHECK(nesting_depth_ + 2 == arena_->size());
  arena_->Pop();  // TODO think to recursion. DNS
}

// TODO move back to inline;
// TODO reset arena when message is Reset()?

constexpr size_t MessageArena::kMessageSize;

MessageArena::MessageArena() {
  blocks_.emplace_front();
}

MessageArena::~MessageArena() = default;

MessageArena::Block::Block() {
  ASAN_POISON_MEMORY_REGION(storage, sizeof(storage));
}

// TODO: who placement news, this or the caller? Make it clear / return void*.
Message* MessageArena::Push() {
  PERFETTO_DCHECK(!blocks_.empty());  // Should never become empty.

  Block* block = &blocks_.back();
  if (PERFETTO_UNLIKELY(block->entries >= Block::kCapacity)) {
    blocks_.emplace_back();
    block = &blocks_.back();
  }
  const auto idx = block->entries++;
  uint8_t* msg = &block->storage[idx * kMessageSize];
  ASAN_UNPOISON_MEMORY_REGION(msg, kMessageSize);
  return reinterpret_cast<Message*>(msg);
}

void MessageArena::Pop() {            // TODO who calls pop? DNS
  PERFETTO_DCHECK(!blocks_.empty());  // Should never become empty.
  Block* block = &blocks_.back();
  PERFETTO_DCHECK(block->entries > 0);
  --block->entries;
  size_t off = block->entries * kMessageSize;
  ASAN_POISON_MEMORY_REGION(&block->storage[off], Block::kCapacityBytes - off);

  // Don't remove the first block to avoid trivial malloc/free calls. The root
  // message is pushed/popped frequently, hitting the allocator all the times
  // is a waste.
  if (block->entries == 0 && blocks_.size() > 1) {
    blocks_.pop_back();
  }
}

Message* MessageArena::at(size_t pos) {
  PERFETTO_DCHECK(pos < size());

  for (auto& block : blocks_) {
    if (pos < block.entries) {
      return reinterpret_cast<Message*>(&block.storage[pos * kMessageSize]);
    }
    pos -= block.entries;
  }
  return nullptr;
}

}  // namespace protozero
