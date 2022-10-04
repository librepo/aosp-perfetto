#include "src/traced/probes/ftrace/ftrace_print_filter.h"

#include "protos/perfetto/config/ftrace/ftrace_config.gen.h"

namespace perfetto {

FtracePrintFilter::FtracePrintFilter(
    const protos::gen::FtraceConfig::PrintFilter& cfg)
    : allow_types(cfg.allow_types()),
      deny_types(cfg.deny_types()),
      default_allow(cfg.default_allow()) {}

bool FtracePrintFilter::KeepPrintEvent(const uint8_t* start, const uint8_t* end) {
  const char* buf_field = start + buf_field_offset;
  if (end <= buf_field)
    return false;

  return IsAllowed(buf_field[0]);
}

bool FtracePrintFilter::IsAllowed(char prefix) const {
  // can be string.find(char)...
  auto test = [](const std::string& filt, char c) {
    for (size_t i = 0; i < filt.size(); i++) {
      if (filt[i] == c)
        return true;
    }
    return false;
  };

  if (test(deny_types, prefix))
    return false;
  if (test(allow_types, prefix))
    return true;
  return default_allow;
}

}  // namespace perfetto
