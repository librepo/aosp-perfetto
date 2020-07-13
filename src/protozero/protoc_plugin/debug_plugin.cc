#include <google/protobuf/compiler/code_generator.h>
#include <google/protobuf/compiler/plugin.h>
#include <google/protobuf/descriptor.pb.h>

using google::protobuf::compiler::GeneratorContext;

class DebugPrinter : public ::google::protobuf::compiler::CodeGenerator {
  bool Generate(const google::protobuf::FileDescriptor* file,
                const std::string& options,
                GeneratorContext* context,
                std::string* error) const override;
};

bool DebugPrinter::Generate(const google::protobuf::FileDescriptor* file,
                            const std::string& options,
                            GeneratorContext* context,
                            std::string* error) const {
#pragma unused(options)
#pragma unused(context)
  google::protobuf::FileDescriptorProto proto;
  file->CopyTo(&proto);
  error->append(proto.DebugString());
  return false;
}

int main(int argc, char** argv) {
  DebugPrinter printer;
  return google::protobuf::compiler::PluginMain(argc, argv, &printer);
}
