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

#ifndef SRC_PROTOVM_VM_H_
#define SRC_PROTOVM_VM_H_

#include "perfetto/protozero/field.h"
#include "protos/perfetto/protovm/instruction.pbzero.h"

#include "executor.h"
#include "interpreter.h"

namespace perfetto {
namespace protovm {

class Vm {
 public:
  Vm(const protos::pbzero::Instructions::Decoder&);
  void ApplyPatch(protozero::ConstBytes packet);
  std::string SerializeIncrementalState() const;

 private:
  Executor executor;
  Interpreter interpreter;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_VM_H_
