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

#include "src/trace_processor/importers/proto/proto_importer_module_registry.h"

#include <vector>
#include "perfetto/ext/base/no_destructor.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
namespace {

std::vector<ProtoImporterModuleFactory>& GetRegisteredFactories() {
  static base::NoDestructor<std::vector<ProtoImporterModuleFactory>> factories;
  return factories.ref();
}

}  // Anonymous namespace.

bool RegisterProtoImporterModuleFactory(ProtoImporterModuleFactory factory) {
  auto& factories = GetRegisteredFactories();

  auto it = std::find_if(factories.begin(), factories.end(),
                         [&](const ProtoImporterModuleFactory& e) -> bool {
                           return factory == e;
                         });
  if (it != factories.end())
    return false;  // A factory should only be registered once.

  factories.emplace_back(factory);
  return true;
}

void RegisterModules(TraceProcessorContext* context) {
  auto& factories = GetRegisteredFactories();
  for (auto& factory : factories) {
    factory(context);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
