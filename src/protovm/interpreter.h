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

#ifndef SRC_PROTOVM_INTERPRETER_H_
#define SRC_PROTOVM_INTERPRETER_H_

#include <optional>
#include "protos/perfetto/protovm/instruction.pbzero.h"

#include "executor.h"

#define PERFETTO_PROTOVM_HANDLE_INSTRUCTION_STATUS(status, on_break_outer, \
                                                   on_abort)               \
  do {                                                                     \
    if (status == Status::BREAK) {                                         \
      on_break_outer;                                                      \
    }                                                                      \
    if (status == Status::ABORT) {                                         \
      on_abort;                                                            \
    }                                                                      \
  } while (0)

namespace perfetto {
namespace protovm {

class Interpreter {
 public:
  explicit Interpreter(const protos::pbzero::Instructions::Decoder& instr,
                       AbstractExecutor& ex)
      : instructions(instr), executor(ex) {}

  bool Execute(ReadCursor src, WriteCursor dst) const {
    return ExecuteInstructions(instructions.instructions(), src, dst) ==
           Status::OK;
  }

 private:
  enum class Status : uint8_t {
    OK,
    BREAK,
    ABORT,
  };

  const protos::pbzero::Instructions::Decoder& instructions;
  AbstractExecutor& executor;  // TODO: devirtualize for better perf?

  Status ExecuteInstructions(::protozero::RepeatedFieldIterator<
                                 ::protozero::ConstBytes> it_instruction,
                             ReadCursor src,
                             WriteCursor dst) const {
    for (; it_instruction; ++it_instruction) {
      auto nested_instruction =
          protos::pbzero::Instruction::Decoder(*it_instruction);
      auto status = ExecuteInstruction(nested_instruction, src, dst);
      if (status == Status::BREAK) {
        break;
      }
      if (status == Status::ABORT) {
        return Status::ABORT;
      }
    }

    return Status::OK;
  }

  Status ExecuteInstruction(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor dst) const {
    if (instruction.has_select()) {
      return ExecuteSelect(instruction, src, dst);
    }

    Status status;
    if (instruction.has_reg_load()) {
      status = ExecuteRegLoad(instruction, src, dst);
    } else if (instruction.has_del()) {
      status = ExecuteDel(instruction, dst);
    } else if (instruction.has_merge()) {
      status = ExecuteMerge(instruction, src, dst);
    } else if (instruction.has_set()) {
      status = ExecuteSet(instruction, src, dst);
    } else {
      return Status::ABORT;  // no instruction / unsupported instruction
    }

    if (status != Status::OK) {
      return status;
    }

    return ExecuteInstructions(instruction.nested_instructions(), src, dst);
  }

  Status ExecuteDel(const protos::pbzero::Instruction::Decoder& instruction,
                    WriteCursor& dst) const {
    bool ok;
    std::tie(dst, ok) = executor.Delete(dst);
    if (!ok) {
      return MakeFailingStatusFromAbortLevel(instruction);
    }
    return Status::OK;
  }

  Status ExecuteMerge(const protos::pbzero::Instruction::Decoder& instruction,
                      ReadCursor src,
                      WriteCursor& dst) const {
    bool ok;
    std::tie(dst, ok) = executor.Merge(src, dst);
    if (!ok) {
      return MakeFailingStatusFromAbortLevel(instruction);
    }
    return Status::OK;
  }

  Status ExecuteSet(const protos::pbzero::Instruction::Decoder& instruction,
                    ReadCursor src,
                    WriteCursor& dst) const {
    bool ok;
    std::tie(dst, ok) = executor.Set(src, dst);
    if (!ok) {
      return MakeFailingStatusFromAbortLevel(instruction);
    }
    return Status::OK;
  }

  Status ExecuteRegLoad(const protos::pbzero::Instruction::Decoder& instruction,
                        ReadCursor src,
                        WriteCursor dst) const {
    protos::pbzero::OpRegLoad::Decoder reg_load(instruction.reg_load());
    CursorEnum selected_cursor =
        !reg_load.has_cursor() ? CursorEnum::SRC
                               : static_cast<CursorEnum>(reg_load.cursor());
    bool ok =
        executor.WriteRegister(src, dst, selected_cursor,
                               static_cast<uint8_t>(reg_load.dst_register()));
    if (!ok) {
      return MakeFailingStatusFromAbortLevel(instruction);
    }
    return Status::OK;
  }

  Status ExecuteSelect(const protos::pbzero::Instruction::Decoder& instruction,
                       ReadCursor src,
                       WriteCursor dst) const {
    protos::pbzero::OpSelect::Decoder select(instruction.select());
    CursorEnum selected_cursor = !select.has_cursor()
                                     ? CursorEnum::SRC
                                     : static_cast<CursorEnum>(select.cursor());
    bool create_if_not_exist =
        select.has_create_if_not_exist() && select.create_if_not_exist();
    assert(
        !(selected_cursor == CursorEnum::SRC &&
          create_if_not_exist));  // TODO: abort (+ log message, stat, what ?),
                                  // message: "incompatible parameters: src
                                  // cursor (read only) + create_if_not_exist"

    return ExecuteSelectRec(instruction, src, dst, selected_cursor,
                            create_if_not_exist, select.relative_path());
  }

  Status ExecuteSelectRec(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor dst,
      CursorEnum selected_cursor,
      bool create_if_not_exist,
      ::protozero::RepeatedFieldIterator<::protozero::ConstBytes>
          it_path_component) const {
    protos::pbzero::OpSelect::Decoder select(instruction.select());

    if (!it_path_component) {
      return ExecuteInstructions(instruction.nested_instructions(), src, dst);
    }

    auto curr_component =
        protos::pbzero::OpSelect::PathComponent::Decoder(*it_path_component);
    ++it_path_component;

    std::optional<protos::pbzero::OpSelect::PathComponent::Decoder>
        next_component =
            it_path_component
                ? std::make_optional(
                      protos::pbzero::OpSelect::PathComponent::Decoder(
                          *it_path_component))
                : std::nullopt;

    if (!curr_component.has_field_id()) {
      return Status::ABORT;  // TODO: program specifies bad bath
    }

    if (curr_component.is_repeated()) {
      for (auto it = executor.IterateRepeatedField(src, dst, selected_cursor,
                                                   curr_component.field_id());
           it; ++it) {
        auto [new_src, new_dst] = *it;
        auto status =
            ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                             create_if_not_exist, it_path_component);
        if (status != Status::OK) {
          return status;
        }
      }
      return Status::OK;
    }

    if (next_component && next_component->has_array_index()) {
      ++it_path_component;
      auto [new_src, new_dst, ok] = executor.EnterRepeatedField(
          src, dst, selected_cursor, curr_component.field_id(),
          next_component->array_index());
      if (!ok) {
        return MakeFailingStatusFromAbortLevel(instruction);
      }
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    if (next_component && next_component->has_map_key_field_id()) {
      ++it_path_component;
      if (!next_component->has_register_to_match()) {
        return Status::ABORT;  // TODO: figure out traced's error handling +
                               // logging
      }
      auto key = executor.ReadRegister(
          static_cast<std::uint8_t>(next_component->register_to_match()));
      if (!key) {
        return Status::ABORT;  // TODO: proper error handling
      }
      auto [new_src, new_dst, ok] = executor.EnterMappedRepeatedField(
          src, dst, selected_cursor, create_if_not_exist,
          curr_component.field_id(), next_component->map_key_field_id(),
          static_cast<uint32_t>(*key));
      if (!ok) {
        return MakeFailingStatusFromAbortLevel(instruction);
      }
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    auto [new_src, new_dst, ok] =
        executor.EnterField(src, dst, selected_cursor, create_if_not_exist,
                            curr_component.field_id());
    if (!ok) {
      return MakeFailingStatusFromAbortLevel(instruction);
    }
    return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                            create_if_not_exist, it_path_component);
  }

  Status MakeFailingStatusFromAbortLevel(
      const protos::pbzero::Instruction::Decoder& instruction) const {
    if (!instruction.has_abort_level()) {
      return Status::OK;
    }

    switch (static_cast<protos::pbzero::Instruction::AbortLevel>(
        instruction.abort_level())) {
      case protos::pbzero::Instruction::AbortLevel::SKIP_CURRENT_INSTRUCTION:
        return Status::OK;
      case protos::pbzero::Instruction::AbortLevel::
          SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER:
        return Status::BREAK;
      case protos::pbzero::Instruction::AbortLevel::ABORT:
        return Status::ABORT;
    }
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_INTERPRETER_H_
