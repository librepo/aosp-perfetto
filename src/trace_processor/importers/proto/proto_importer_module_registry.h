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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PROTO_IMPORTER_MODULE_REGISTRY_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PROTO_IMPORTER_MODULE_REGISTRY_H_

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

// RegisterProtoImporterModuleFactory() adds a factory function to the registry.
// A registered factory function can later be used to register all supported
// ProtoImporterModules to the TraceProcessorContext in calling
// RegisterModules().
using ProtoImporterModuleFactory = void (*)(TraceProcessorContext*);
bool RegisterProtoImporterModuleFactory(ProtoImporterModuleFactory);

// Called to intialize the TraceProcessorContext with all supported modules.
void RegisterModules(TraceProcessorContext*);

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PROTO_IMPORTER_MODULE_REGISTRY_H_
