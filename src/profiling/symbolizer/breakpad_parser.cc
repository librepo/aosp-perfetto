#include "src/profiling/symbolizer/breakpad_parser.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace profiling {

BreakpadParser::BreakpadParser(const std::string& file_path)
    : file_path_(file_path) {}

bool BreakpadParser::ParseFile() {
  std::string file_contents;
  auto fd = base::OpenFile(file_path_, O_RDONLY);
  // Read the contents of the file into file_contents
  PERFETTO_DCHECK(fd);
  base::ReadFileDescriptor(fd.get(), &file_contents);
  // Create StringSplitter objects for each line
  // so that lines thatspecific lines can be used to
  // creat StringSplitter objects for words on that line
  base::StringSplitter lines(file_contents, '\n');
  std::string module_label = "MODULE";
  if (lines.Next()) {
    base::StringSplitter words(lines.cur_token(), ' ');
    if (words.Next() && words.cur_token() != module_label) {
      PERFETTO_PLOG("Breakpad file does not begin with %s record.\n",
                    module_label.c_str());
      return false;
    }
  } else {
    return false;
  }

  std::string func_label = "FUNC";
  int num_func_record_params = 4;
  while (lines.Next()) {
    base::StringSplitter words(lines.cur_token(), ' ');
    // Check to see if the first word indicates a FUNC record
    // If it is, create a Symbol struct and add tokens from words
    if (words.Next() && words.cur_token() == func_label) {
      Symbol* new_symbol = new Symbol;
      // const Symbol& symbol_ref = new_symbol;
      if (new_symbol == nullptr)
        return false;
      words.Next();
      // There can be either 4 or 5 FUNC record tokens. The second token, 'm' is
      // optional.
      std::string optional_arg = "m";
      if (words.cur_token() == optional_arg)
        num_func_record_params = 5;
      std::vector<std::string> token_vector;
      int token_count = 0;
      while (words.cur_token() != nullptr) {
        if (token_count == 0 && words.cur_token() != optional_arg) {
          // Start address must be converted from string format to uint64.
          const std::string& string_address = words.cur_token();
          auto optional_address = base::StringToInt64(string_address, 16);
          if (!optional_address.has_value()) {
            // The field was not formatted properly in hexadecimal.
            PERFETTO_PLOG("Address %s should be hexadecimal.\n",
                          words.cur_token());
            return false;
          }
          new_symbol->start_address = static_cast<uint64_t>(*optional_address);
          PERFETTO_LOG("start_address: %ld\n", new_symbol->start_address);
        } else if (token_count >= num_func_record_params - 1) {
          // All other tokens are part of the function name. These tokens must
          // be rejoined.
          token_vector.emplace_back(std::string(words.cur_token()));
        }
        token_count++;
        words.Next();
      }

      std::string joined_string = base::Join(token_vector, " ");
      new_symbol->symbol_name = joined_string;

      symbols_.emplace_back(*new_symbol);
      PERFETTO_LOG("symbol_count: %ld\n", symbols().size());
    }
  }

  return true;
}  // namespace

}  // namespace profiling
}  // namespace perfetto
