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

#include "src/protovm/executor.h"
#include "src/protovm/ro_cursor.h"
#include "src/protovm/rw_proto.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

class Interpreter {
 public:
  explicit Interpreter(const protos::pbzero::Instructions::Decoder& instr,
                       AbstractExecutor& ex)
      : instructions_(instr), executor_(ex) {}

  Status Execute(RoCursor src, RwProto::Cursor dst) const {
    return ExecuteInstructions(instructions_.instructions(), src, dst);
  }

 private:
  const protos::pbzero::Instructions::Decoder& instructions_;
  AbstractExecutor& executor_;

  Status ExecuteInstructions(::protozero::RepeatedFieldIterator<
                                 ::protozero::ConstBytes> it_instruction,
                             RoCursor src,
                             RwProto::Cursor dst) const {
    for (; it_instruction; ++it_instruction) {
      auto instruction = protos::pbzero::Instruction::Decoder(*it_instruction);
      auto status = ExecuteInstruction(instruction, src, dst);

      if (status == Status::kError) {
        auto abort_level =
            instruction.has_abort_level()
                ? static_cast<
                      perfetto::protos::pbzero::Instruction::AbortLevel>(
                      instruction.abort_level())
                : protos::pbzero::Instruction::AbortLevel::
                      SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER;
        if (abort_level == protos::pbzero::Instruction::AbortLevel::
                               SKIP_CURRENT_INSTRUCTION_AND_BREAK_OUTER) {
          break;
        }
        if (abort_level == protos::pbzero::Instruction::AbortLevel::ABORT) {
          return Status::kAbort;
        }
      }

      if (status == Status::kAbort) {
        return Status::kAbort;
      }
    }

    return Status::kOk;
  }

  Status ExecuteInstruction(
      const protos::pbzero::Instruction::Decoder& instruction,
      RoCursor src,
      RwProto::Cursor dst) const {
    if (instruction.has_select()) {
      return ExecuteSelect(instruction, src, dst);
    }

    Status status;
    if (instruction.has_reg_load()) {
      status = ExecuteRegLoad(instruction, src, dst);
    } else if (instruction.has_del()) {
      status = ExecuteDel(dst);
    } else if (instruction.has_merge()) {
      status = ExecuteMerge(src, dst);
    } else if (instruction.has_set()) {
      status = ExecuteSet(src, dst);
    } else {
      PERFETTO_ELOG("Unsupported instruction");
      return Status::kAbort;
    }

    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);

    return ExecuteInstructions(instruction.nested_instructions(), src, dst);
  }

  Status ExecuteDel(RwProto::Cursor& dst) const {
    Status status;
    std::tie(dst, status) = executor_.Delete(dst);
    return status;
  }

  Status ExecuteMerge(RoCursor src, RwProto::Cursor& dst) const {
    Status status;
    std::tie(dst, status) = executor_.Merge(src, dst);
    return status;
  }

  Status ExecuteSet(RoCursor src, RwProto::Cursor& dst) const {
    Status status;
    std::tie(dst, status) = executor_.Set(src, dst);
    return status;
  }

  Status ExecuteRegLoad(const protos::pbzero::Instruction::Decoder& instruction,
                        RoCursor src,
                        RwProto::Cursor dst) const {
    protos::pbzero::OpRegLoad::Decoder reg_load(instruction.reg_load());
    CursorEnum selected_cursor =
        !reg_load.has_cursor() ? CursorEnum::SRC
                               : static_cast<CursorEnum>(reg_load.cursor());
    auto status =
        executor_.WriteRegister(src, dst, selected_cursor,
                                static_cast<uint8_t>(reg_load.dst_register()));
    return status;
  }

  Status ExecuteSelect(const protos::pbzero::Instruction::Decoder& instruction,
                       RoCursor src,
                       RwProto::Cursor dst) const {
    protos::pbzero::OpSelect::Decoder select(instruction.select());
    CursorEnum selected_cursor = !select.has_cursor()
                                     ? CursorEnum::SRC
                                     : static_cast<CursorEnum>(select.cursor());
    bool create_if_not_exist =
        select.has_create_if_not_exist() && select.create_if_not_exist();

    if (selected_cursor == CursorEnum::SRC && create_if_not_exist) {
      PERFETTO_ELOG(
          "Incompatible parameters: src cursor (read only) + "
          "create_if_not_exist");
      return Status::kAbort;
    }

    return ExecuteSelectRec(instruction, src, dst, selected_cursor,
                            create_if_not_exist, select.relative_path());
  }

  Status ExecuteSelectRec(
      const protos::pbzero::Instruction::Decoder& instruction,
      RoCursor src,
      RwProto::Cursor dst,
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
      PERFETTO_ELOG(
          "Select instruction has invalid path. Expected a field_id.");
      return Status::kAbort;
    }

    // iterate repeated fields
    if (curr_component.is_repeated()) {
      auto [it, status_it] = executor_.IterateRepeatedField(
          src, dst, selected_cursor, curr_component.field_id());
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status_it);
      for (; it; ++it) {
        auto [new_src, new_dst] = *it;
        auto status =
            ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                             create_if_not_exist, it_path_component);
        PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
      }
      return Status::kOk;
    }

    // enter repeated field
    if (next_component && next_component->has_array_index()) {
      ++it_path_component;
      auto [new_src, new_dst, status] = executor_.EnterRepeatedField(
          src, dst, selected_cursor, curr_component.field_id(),
          next_component->array_index());
      PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    // enter mapped field
    if (next_component && next_component->has_map_key_field_id()) {
      ++it_path_component;
      if (!next_component->has_register_to_match()) {
        PERFETTO_ELOG(
            "Path component of type map_key_field must provide "
            "register_to_match");
        return Status::kAbort;
      }
      auto reg_id = static_cast<uint8_t>(next_component->register_to_match());
      auto [key, reg_status] = executor_.ReadRegister(reg_id);
      if (reg_status != Status::kOk) {
        PERFETTO_ELOG("Failed to read register %u", reg_id);
        return Status::kAbort;
      }
      auto [new_src, new_dst, enter_status] =
          executor_.EnterMappedRepeatedField(
              src, dst, selected_cursor, create_if_not_exist,
              curr_component.field_id(), next_component->map_key_field_id(),
              static_cast<uint32_t>(key));
      PERFETTO_RETURN_IF_STATUS_NOT_OK(enter_status);
      return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                              create_if_not_exist, it_path_component);
    }

    // enter field
    auto [new_src, new_dst, status] =
        executor_.EnterField(src, dst, selected_cursor, create_if_not_exist,
                             curr_component.field_id());
    PERFETTO_RETURN_IF_STATUS_NOT_OK(status);
    return ExecuteSelectRec(instruction, new_src, new_dst, selected_cursor,
                            create_if_not_exist, it_path_component);
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_INTERPRETER_H_
