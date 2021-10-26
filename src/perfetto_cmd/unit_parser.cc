#include "src/perfetto_cmd/unit_parser.h"

#include <cstdint>
#include <string>
#include <vector>

#include "include/perfetto/ext/base/optional.h"

namespace perfetto {
namespace {

using ValueUnit = std::pair<uint64_t, std::string>;
using UnitMultiplier = std::pair<const char*, uint64_t>;

base::Optional<ValueUnit> SplitValueAndUnit(const std::string& arg) {
  char* end;
  if (arg.empty())
    return base::nullopt;
  uint64_t value = strtoull(arg.c_str(), &end, 10);
  if (end == arg.data())
    return base::nullopt;
  std::string unit = arg.substr(static_cast<size_t>(end - arg.data()));
  return base::Optional<ValueUnit>(ValueUnit(value, unit));
}

base::Optional<uint64_t> ConvertValue(
    const std::string& arg,
    const std::vector<UnitMultiplier>& units) {
  if (arg.empty() || arg == "0") {
    return 0u;
  }

  base::Optional<ValueUnit> value_unit = SplitValueAndUnit(arg);
  if (!value_unit)
    return base::nullopt;

  for (const auto& unit_multiplier : units) {
    if (value_unit->second != unit_multiplier.first)
      continue;
    return value_unit->first * unit_multiplier.second;
  }
  return base::nullopt;
}

}  // namespace

base::Optional<uint64_t> ConvertTimeToMs(const std::string& arg) {
  return ConvertValue(arg, {
                               {"ms", 1},
                               {"s", 1000},
                               {"m", 1000 * 60},
                               {"h", 1000 * 60 * 60},
                           });
}

base::Optional<uint64_t> ConvertSizeToKb(const std::string& arg) {
  return ConvertValue(arg, {
                               {"kb", 1},
                               {"mb", 1024},
                               {"gb", 1024 * 1024},
                               {"k", 1},
                               {"m", 1024},
                               {"g", 1024 * 1024},
                           });
}

}  // namespace perfetto
