
#include "src/profiling/symbolizer/breakpad_symbolizer.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/ext/base/string_writer.h"
#include "src/profiling/symbolizer/breakpad_parser.h"

namespace perfetto {
namespace profiling {

namespace {

std::string MakeFilePath(const std::string& build_id) {
  char file_path[1000];
  // The directory of the symbol file is stored in an environment variable.
  const char* kSymbolDir = getenv("BREAKPAD_SYMBOL_DIR");
  const char* kBreakpadSuffix = ".breakpad";
  // Append file name to symbol directory path using |build_id| and
  // |kBreakpadSuffix|.
  base::StringWriter file_path_writer(file_path, base::ArraySize(file_path));
  file_path_writer.AppendString(kSymbolDir, strlen(kSymbolDir));
  file_path_writer.AppendString(build_id.c_str(), build_id.size());
  file_path_writer.AppendString(kBreakpadSuffix, strlen(kBreakpadSuffix));
  return file_path_writer.GetStringView().ToStdString();
}

}  // namespace

BreakpadSymbolizer::BreakpadSymbolizer(){};

std::vector<std::vector<SymbolizedFrame>> BreakpadSymbolizer::Symbolize(
    const std::string&,
    const std::string& build_id,
    uint64_t,
    const std::vector<uint64_t>& address) {
  std::vector<std::vector<SymbolizedFrame>> result;
  std::string file_path;

  // Check to see if the |file_path_for_testing_| member is populated. If it is,
  // this file must be used.
  if (FileForTesting().empty()) {
    file_path.append(MakeFilePath(build_id).c_str());
  } else {
    file_path.append(FileForTesting().ToStdString());
  }

  BreakpadParser parser(file_path);
  if (!parser.ParseFile()) {
    return {};
  }

  // Add each address's function name to the |result| vector.
  for (auto addr : address) {
    SymbolizedFrame frame;
    base::Optional<std::string> opt_func_name = parser.GetSymbol(addr);
    if (opt_func_name) {
      frame.function_name = *opt_func_name;
    }
    result.insert(result.end(), {frame});
  }
	
  return result;
}

}  // namespace profiling
}  // namespace perfetto
