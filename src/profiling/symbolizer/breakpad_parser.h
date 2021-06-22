#ifndef SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_
#define SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_

#include <string>
#include <vector>

namespace perfetto {
namespace profiling {

// The BreakpadParser class is used to parse a breakpad file and store data on
// symbols, including function names, start addresses and function sizes. The
// class is instantiated with the file_path of the file to be parsed. The class
// has the method to parse a file specified by the file_path_ member and search
// for a symbol given an address.
class BreakpadParser {
 public:
  struct Symbol {
    // start_address is the address where a given symbol
    uint64_t start_address;
    // the length in bytes of the function's instructions
    size_t function_size;
    // symbol_name is the human-readable name for the symbol
    std::string symbol_name;
  };

  explicit BreakpadParser(const std::string& file_path);

  // The BreakpadParser class is not copyable. Move contructor implicitly
  // delted.
  BreakpadParser(const BreakpadParser& other);
  BreakpadParser& operator=(const BreakpadParser& other) = delete;

  // Fills in |symbols_| by parsing the breakpad file given.
  bool ParseFile();

  // Given an address, GetSymbol searches the symbols_ vector for the Symbol
  // object associated with that address
  const Symbol GetSymbol(uint64_t address);

  const std::vector<Symbol>& symbols() const { return symbols_; }

 private:
  // Uses the file_path_ member to copy the contents of a file into a string
  std::string GetFileContents();

  bool ParseIfFuncRecord(const char* current_line);

  std::vector<Symbol> symbols_;
  std::string file_path_;
};
}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_
