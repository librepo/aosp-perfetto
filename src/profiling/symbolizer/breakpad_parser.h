#ifndef SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_
#define SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_

#include <string>
#include <vector>

namespace perfetto {
namespace profiling {
class BreakpadParser {
 public:
  struct Symbol {
    // start_address is the address where a given symbol
    // symbol_name is the human-readable name for the symbol
    uint64_t start_address;
    std::string symbol_name;
  };

  explicit BreakpadParser(const std::string& file_path);

  // The BreakpadParser class is not copyable. Move contructor implicitly
  // delted.
  BreakpadParser(const BreakpadParser& other);
  BreakpadParser& operator=(const BreakpadParser& other) = delete;

  // Fills in |symbols_| by parsing the breakpad file given.
  bool ParseFile();

  const std::vector<Symbol>& symbols() const { return symbols_; }

 private:
  std::vector<Symbol> symbols_;
  std::string file_path_;
};
}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_SYMBOLIZER_BREAKPAD_PARSER_H_
