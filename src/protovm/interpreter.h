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
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

class Interpreter {
 public:
  explicit Interpreter(const protos::pbzero::Instructions::Decoder& instr,
                       AbstractExecutor& ex)
      : instructions(instr), executor(ex) {}

  bool Execute(ReadCursor src, WriteCursor dst) const {
    return ExecuteInstructions(instructions.instructions(), src, dst) ==
           InterpreterStatus::OK;
  }

 private:
  enum class InterpreterStatus : uint8_t {
    OK,
    BREAK,
    ABORT,
  };

  const protos::pbzero::Instructions::Decoder& instructions;
  AbstractExecutor& executor;  // TODO: devirtualize for better perf?

  InterpreterStatus ExecuteInstructions(
      ::protozero::RepeatedFieldIterator<::protozero::ConstBytes>
          it_instruction,
      ReadCursor src,
      WriteCursor dst) const {
    for (; it_instruction; ++it_instruction) {
      auto nested_instruction =
          protos::pbzero::Instruction::Decoder(*it_instruction);
      auto status = ExecuteInstruction(nested_instruction, src, dst);
      if (status == InterpreterStatus::BREAK) {
        // INSPECT instruction abort level and simplifies ExecuteXYZ (if
        // possible)
        break;
      }
      if (status == InterpreterStatus::ABORT) {
        return InterpreterStatus::ABORT;
      }
    }

    return InterpreterStatus::OK;
  }

  InterpreterStatus ExecuteInstruction(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor dst) const {
    if (instruction.has_select()) {
      return ExecuteSelect(instruction, src, dst);
    }

    InterpreterStatus status;
    if (instruction.has_reg_load()) {
      status = ExecuteRegLoad(instruction, src, dst);
    } else if (instruction.has_del()) {
      status = ExecuteDel(instruction, dst);
    } else if (instruction.has_merge()) {
      status = ExecuteMerge(instruction, src, dst);
    } else if (instruction.has_set()) {
      status = ExecuteSet(instruction, src, dst);
    } else {
      return InterpreterStatus::ABORT;  // no instruction / unsupported
                                        // instruction
    }

    if (status != InterpreterStatus::OK) {
      return status;
    }

    return ExecuteInstructions(instruction.nested_instructions(), src, dst);
  }

  InterpreterStatus ExecuteDel(
      const protos::pbzero::Instruction::Decoder& instruction,
      WriteCursor& dst) const {
    Status status;
    std::tie(dst, status) = executor.Delete(dst);
    if (status != Status::OK) {
      return MakeFailingStatusFromAbortLevel(status, instruction);
    }
    return InterpreterStatus::OK;
  }

  InterpreterStatus ExecuteMerge(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor& dst) const {
    Status status;
    std::tie(dst, status) = executor.Merge(src, dst);
    if (status != Status::OK) {
      return MakeFailingStatusFromAbortLevel(status, instruction);
    }
    return InterpreterStatus::OK;
  }

  InterpreterStatus ExecuteSet(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor& dst) const {
    Status status;
    std::tie(dst, status) = executor.Set(src, dst);
    if (status != Status::OK) {
      return MakeFailingStatusFromAbortLevel(status, instruction);
    }
    return InterpreterStatus::OK;
  }

  InterpreterStatus ExecuteRegLoad(
      const protos::pbzero::Instruction::Decoder& instruction,
      ReadCursor src,
      WriteCursor dst) const {
    protos::pbzero::OpRegLoad::Decoder reg_load(instruction.reg_load());
    CursorEnum selected_cursor =
        !reg_load.has_cursor() ? CursorEnum::SRC
                               : static_cast<CursorEnum>(reg_load.cursor());
    Status status =
        executor.WriteRegister(src, dst, selected_cursor,
                               static_cast<uint8_t>(reg_load.dst_register()));
    if (status != Status::OK) {
      return MakeFailingStatusFromAbortLevel(status, instruction);
    }
    return InterpreterStatus::OK;
  }

  InterpreterStatus ExecuteSelect(
      const protos::pbzero::Instruction::Decoder& instruction,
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

  InterpreterStatus ExecuteSelectRec(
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
      return InterpreterStatus::ABORT;  // TODO: program specifies bad bath
    }

    if (curr_component.is_repeated()) {
      auto [it, status_it] = executor.IterateRepeatedField(
          src, dst, selected_cursor, curr_component.field_id());
      if (status_it != Status::OK) {
        return MakeFailingStatusFromAbortLevel(status_it, instruction);
      }
      for (; it; ++it) {
        auto [new_src, new_dst] = *it;
        auto status =
            ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                             create_if_not_exist, it_path_component);
        if (status != InterpreterStatus::OK) {
          return status;
        }
      }
      return InterpreterStatus::OK;
    }

    if (next_component && next_component->has_array_index()) {
      ++it_path_component;
      auto [new_src, new_dst, status] = executor.EnterRepeatedField(
          src, dst, selected_cursor, curr_component.field_id(),
          next_component->array_index());
      if (status != Status::OK) {
        return MakeFailingStatusFromAbortLevel(status, instruction);
      }
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    if (next_component && next_component->has_map_key_field_id()) {
      ++it_path_component;
      if (!next_component->has_register_to_match()) {
        return InterpreterStatus::ABORT;  // TODO: figure out traced's error
                                          // handling + logging
      }
      auto [key, reg_status] = executor.ReadRegister(
          static_cast<std::uint8_t>(next_component->register_to_match()));
      if (reg_status != Status::OK) {
        return InterpreterStatus::ABORT;  // TODO: proper error handling
      }
      auto [new_src, new_dst, enter_status] = executor.EnterMappedRepeatedField(
          src, dst, selected_cursor, create_if_not_exist,
          curr_component.field_id(), next_component->map_key_field_id(),
          static_cast<uint32_t>(key));
      if (enter_status != Status::OK) {
        return MakeFailingStatusFromAbortLevel(enter_status, instruction);
      }
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    auto [new_src, new_dst, status] =
        executor.EnterField(src, dst, selected_cursor, create_if_not_exist,
                            curr_component.field_id());
    if (status != Status::OK) {
      return MakeFailingStatusFromAbortLevel(status, instruction);
    }
    return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                            create_if_not_exist, it_path_component);
  }

  InterpreterStatus MakeFailingStatusFromAbortLevel(
      Status status,
      const protos::pbzero::Instruction::Decoder& instruction) const {
    if (status == Status::LOGIC_ERROR) {
      return InterpreterStatus::ABORT;
    }

    if (!instruction.has_abort_level()) {
      return InterpreterStatus::BREAK;
    }

    switch (static_cast<protos::pbzero::Instruction::AbortLevel>(
        instruction.abort_level())) {
      case protos::pbzero::Instruction::AbortLevel::SKIP_CURRENT_INSTRUCTION:
        return InterpreterStatus::OK;
      case protos::pbzero::Instruction::AbortLevel::
          SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER:
        return InterpreterStatus::BREAK;
      case protos::pbzero::Instruction::AbortLevel::ABORT:
        return InterpreterStatus::ABORT;
    }
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_INTERPRETER_H_
