#ifndef SRC_PROFILING_SYMBOLIZER_BREAKPAD_SYMBOLIZER_H_
#define SRC_PROFILING_SYMBOLIZER_BREAKPAD_SYMBOLIZER_H_

#include "perfetto/ext/base/string_view.h"
#include "src/profiling/symbolizer/symbolizer.h"

namespace perfetto {
namespace profiling {

class BreakpadSymbolizer : public Symbolizer {
 public:
  BreakpadSymbolizer();

  BreakpadSymbolizer(BreakpadSymbolizer&& other) = default;
  BreakpadSymbolizer& operator=(BreakpadSymbolizer&& other) = default;

  // |mapping_name| and |load_bias| are not used.
  std::vector<std::vector<SymbolizedFrame>> Symbolize(
      const std::string&,
      const std::string& build_id,
      uint64_t,
      const std::vector<uint64_t>& address) override;

  void SetFileForTesting(const std::string& path) {
    file_path_for_testing_ = base::StringView(path);
  }

  base::StringView FileForTesting() { return file_path_for_testing_; }

 private:
  base::StringView file_path_for_testing_ = base::StringView();
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_SYMBOLIZER_BREAKPAD_SYMBOLIZER_H_
