#include "src/traced/probes/ftrace/ftrace_print_filter.h"

#include <cstring>

#include "protos/perfetto/config/ftrace/ftrace_config.gen.h"

namespace perfetto {
namespace {
using ::perfetto::protos::gen::FtraceConfig;

bool Matches(const std::string& prefix, const char* start, size_t size) {
  if (prefix.size() > size) {
    return false;
  }
  return strncmp(prefix.c_str(), start, prefix.size()) == 0;
}

}  // namespace

FtracePrintFilter::FtracePrintFilter(const FtraceConfig::PrintFilter& conf) {
  rules_.reserve(conf.rules().size());
  for (const FtraceConfig::PrintFilter::Rule& conf_rule : conf.rules()) {
    Rule rule;
    rule.allow = conf_rule.allow();
    rule.prefix = conf_rule.prefix();
    rules_.push_back(std::move(rule));
  }
}

bool FtracePrintFilter::IsAllowed(const char* start, size_t size) const {
  for (const Rule& rule : rules_) {
    if (Matches(rule.prefix, start, size)) {
      return rule.allow;
    }
  }
  return true;
}

}  // namespace perfetto
