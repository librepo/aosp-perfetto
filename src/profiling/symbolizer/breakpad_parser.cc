#include "src/profiling/symbolizer/breakpad_parser.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace profiling {

namespace {

bool ParseModuleLine(const char* first_line) {
  base::StringSplitter words(first_line, ' ');
  const char* kModuleLabel = "MODULE";
  if (words.Next() && strcmp(words.cur_token(), kModuleLabel) != 0) {
    PERFETTO_PLOG("Breakpad file does not begin with %s record.\n",
                  kModuleLabel);
    return false;
  }
  return true;
}
}  // namespace

BreakpadParser::BreakpadParser(const std::string& file_path)
    : file_path_(file_path) {}

std::string BreakpadParser::GetFileContents() {
  std::string file_contents;
  base::ScopedFile fd = base::OpenFile(file_path_, O_RDONLY);
  // Read the contents of the file into file_contents
  PERFETTO_DCHECK(fd);
  base::ReadFileDescriptor(fd.get(), &file_contents);

  return file_contents;
}

bool BreakpadParser::ParseIfFuncRecord(const char* current_line) {
  // This is the function that will actually parse an individual line.
  // Structure of a FUNC record:
  // FUNC [m] address size parameter_size name
  /* m: The m field is optional. If present it indicates that multiple symbols
     reference this function's instructions. (In which case, only one symbol
     name is mentioned within the breakpad file.) address: The start address of
     the function relative to the module's load address. size: The length in
     bytes of function's instructions. parameter_size: A hexadecimal number
     indicating the size, in bytes, of the arguments pushed on the stack for
     this function. name: The function name. This field may contain spaces.
  */
  // More info at
  // https://chromium.googlesource.com/breakpad/breakpad/+/HEAD/docs/symbol_files.md

  const char* kFuncLabel = "FUNC";
  int num_func_record_params = 4;
  base::StringSplitter words(current_line, ' ');
  // Check to see if the first word indicates a FUNC record
  // If it is, create a Symbol struct and add tokens from words
  // If it isn't the function can just return true and resume parsing file
  if (!(words.Next() && strcmp(words.cur_token(), kFuncLabel) == 0)) {
    return true;
  }

  Symbol new_symbol;
  words.Next();
  // There can be either 4 or 5 FUNC record tokens. The second token, 'm' is
  // optional.
  const char* optional_arg = "m";
  if (strcmp(words.cur_token(), optional_arg) == 0) {
    return true;
  }

  std::string joined_string;
  int token_count = 0;
  while (words.cur_token() != nullptr) {
    if (token_count == 0 && strcmp(words.cur_token(), optional_arg) != 0) {
      // Start address must be converted from string format to uint64.
      const std::string& string_address = words.cur_token();
      auto optional_address = base::StringToInt64(string_address, 16);
      if (!optional_address.has_value()) {
        // The field was not formatted properly in hexadecimal.
        PERFETTO_PLOG("Address %s should be hexadecimal.\n", words.cur_token());
        return false;
      }
      new_symbol.start_address = static_cast<uint64_t>(*optional_address);
    } else if (token_count >= num_func_record_params - 1) {
      // All other tokens are part of the function name. These tokens must
      // be rejoined.
      if (token_count > num_func_record_params - 1) {
        joined_string.append(" ");
      }
      joined_string.append(words.cur_token());
    }
    token_count++;
    words.Next();
  }
  new_symbol.symbol_name = joined_string;

  symbols_.emplace_back(new_symbol);

  return true;
}

bool BreakpadParser::ParseFile() {
  std::string file_contents = GetFileContents();
  // Create StringSplitter objects for each line
  // so that lines thatspecific lines can be used to
  // creat StringSplitter objects for words on that line
  base::StringSplitter lines(file_contents, '\n');
  if (lines.Next() && !ParseModuleLine(lines.cur_token())) {
    return false;
  }

  while (lines.Next()) {
    if (!ParseIfFuncRecord(lines.cur_token())) {
      return false;
    }
  }

  return true;
}

}  // namespace profiling
}  // namespace perfetto
