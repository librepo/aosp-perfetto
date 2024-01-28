/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/base/argparser/argparser.h"

#include <stdio.h>

#include <algorithm>
#include <optional>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/getopt.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace base {

ArgParser::ArgParser() {
  AddHelpSection("");  // Add the default (empty) help section.
  Add("--help", 'h').Help("Show this message");
}

bool ArgParser::Parse(int argc, char** argv) {
  // Reset previously parsed values.
  for (auto& arg : args_)
    arg.value_ = Arg::ParsedValue();
  if (positional_args_)
    positional_args_->args_.clear();

  // Build the getopt options.
  std::vector<option> long_options;
  std::string short_options;
  long_options.reserve(args_.size());
  short_options.reserve(args_.size() * 2);
  base::FlatHashMap<int, Arg*> getopt_keys;
  int last_key = 1000;
  for (auto& arg : args_) {
    int key = arg.short_opt_ ? static_cast<int>(arg.short_opt_) : ++last_key;
    getopt_keys.Insert(key, &arg);
    long_options.emplace_back(
        option{arg.long_opt_.c_str(),
               arg.arg_ == Arg::NO_ARG ? no_argument : required_argument,
               nullptr, key});
    if (arg.short_opt_ != '\0') {
      short_options.append(1, arg.short_opt_);
      if (arg.arg_ != Arg::NO_ARG)
        short_options.append(1, ':');
    }
  }                                                           // for (args_)
  long_options.emplace_back(option{nullptr, 0, nullptr, 0});  // getopt EOF.

  auto print_usage = [&](bool ret, std::string extra = "") {
    if (!omit_usage_on_error_for_testing_) {
      puts(GenHelpMsg(argc > 0 ? argv[0] : nullptr).c_str());
    }
    if (!extra.empty())
      printf("%s\n", extra.c_str());
    fflush(stdout);
    return ret;
  };

  if (argc <= 1)
    return print_usage(false);

  // Reset getopt state.
  optind = 0;
  opterr = 1;
  optarg = nullptr;
#if PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)
  optreset = 1;
#endif

  // Parse the cmdline with getopt.
  for (;;) {
    int option = getopt_long(argc, argv, short_options.c_str(),
                             long_options.data(), nullptr);

    if (option == -1)
      break;  // EOF.

    if (option == 'h')
      return print_usage(true);

    Arg** it = getopt_keys.Find(option);
    if (it == nullptr)
      return print_usage(false);

    Arg& arg = **it;
    arg.value_.is_set_ = true;
    PERFETTO_CHECK(arg.arg_ == Arg::NO_ARG || optarg != nullptr);
    switch (arg.arg_) {
      case Arg::NO_ARG:
        break;
      case Arg::STRING_ARG:
        arg.value_.str_val_ = std::string(optarg);
        break;
      case Arg::INT_ARG:
        arg.value_.str_val_ = std::string(optarg);
        std::optional<int64_t> n = base::CStringToInt64(optarg);
        if (!n.has_value())
          return print_usage(false,
                             "--" + arg.long_opt_ + " arg must be an number");
        arg.value_.int_val_ = n.value();
        break;
    }
  }

  for (int i = optind; i < argc; i++) {
    if (!positional_args_.has_value()) {
      return print_usage(
          false, "Unexpected positional argument: " + std::string(argv[i]));
    }
    positional_args_->args_.emplace_back(argv[i]);
  }

  // Check deps.
  for (auto& arg : args_) {
    if (!arg.is_set())
      continue;
    for (auto* dep : arg.deps_) {
      if (!dep->GetFirstArgSet()) {
        return print_usage(
            false, "Option " + arg.GetName() + " requires " + dep->GetName());
      }
    }
  }  // for (args_)

  // Check mutexes
  for (const auto& mutex : mutexes_) {
    const ArgOrGroup* other = nullptr;
    for (const ArgOrGroup* arg_or_group : mutex) {
      const Arg* arg_set = arg_or_group->GetFirstArgSet();
      if (!arg_set)
        continue;
      if (other) {
        std::string err = arg_or_group->GetName() + " and " + other->GetName() +
                          " are mutually exclusive";
        return print_usage(false, std::move(err));
      }
      other = arg_or_group;
    }
  }  // for (mutexes_)

  return true;
}

Arg& ArgParser::Add(std::string long_opt, char short_opt) {
  PERFETTO_CHECK(base::StartsWith(long_opt, "--"));
  long_opt.erase(0, 2);
  args_.emplace_back(long_opt, short_opt);
  return args_.back();
}

PositionalArgs& ArgParser::AddPositionalArgs() {
  const bool AddPositionalArgs_already_called = positional_args_.has_value();
  PERFETTO_CHECK(!AddPositionalArgs_already_called);
  positional_args_.emplace();
  return *positional_args_;
}

ArgGroup& ArgParser::AddGroup(std::string name) {
  groups_.emplace_back(name);
  return groups_.back();
}

const std::string& ArgParser::AddHelpSection(std::string name) {
  auto it = std::find(help_sections_.begin(), help_sections_.end(), name);
  if (it != help_sections_.end()) {
    return *it;
  }
  help_sections_.emplace_back(std::move(name));
  return help_sections_.back();
}

ArgParser& ArgParser::MutuallyExclusive(
    std::initializer_list<std::reference_wrapper<const ArgOrGroup>> opts) {
  mutexes_.emplace_back();
  for (const ArgOrGroup& arg : opts)
    mutexes_.back().emplace_back(&arg);
  return *this;
}

std::string ArgParser::GenHelpMsg(const char* argv0) {
  static auto wrap = [](const std::string& src, size_t cols, size_t indent) {
    std::string txt;
    size_t col = indent;
    size_t last_space = 0;
    for (char c : src) {
      if (c == ' ') {
        last_space = txt.size();
      }
      txt += c;
      if (++col >= cols) {
        if (last_space) {
          col = indent + txt.size() - last_space;
          txt.replace(last_space, 1, "\n" + std::string(indent, ' '));
          last_space = 0;
        }
      }
      if (c == '\n') {
        txt += std::string(indent, ' ');
        col = 0;
        last_space = 0;
      }
    }
    return txt;
  };  // wrap()

  // Update the help sections.
  for (const Arg& arg : args_)
    AddHelpSection(arg.help_section_);

  std::string msg = "Usage:";
  if (argv0) {
    msg += " ";
    msg += argv0;
  }

  static constexpr size_t kOptColSize = 28;
  static constexpr size_t kMaxCols = 80;
  for (const std::string& help_section : help_sections_) {
    if (!help_section.empty()) {
      msg += "\n\n" + help_section + ":";
    }
    for (const Arg& arg : args_) {
      if (arg.help_section_ != help_section) {
        continue;
      }
      msg += "\n";
      const size_t line_start = msg.size();
      msg += "  --" + arg.long_opt_;
      if (!arg.arg_name_.empty())
        msg += "=" + arg.arg_name_;
      if (arg.short_opt_)
        msg += " -" + std::string(1, arg.short_opt_);
      const size_t line_size = msg.size() - line_start;
      if (line_size < kOptColSize)
        msg.append(kOptColSize - line_size, ' ');
      msg += " : ";
      msg += wrap(arg.description_, kMaxCols, kOptColSize + 3);
    }  // for (arg)
  }    // for (help_group)
  msg += "\n";
  return msg;
}

Arg::Arg(std::string long_opt, char short_opt)
    : long_opt_(std::move(long_opt)), short_opt_(short_opt) {}

Arg::~Arg() = default;

const Arg* Arg::GetFirstArgSet() const {
  return is_set() ? this : nullptr;
}

std::string Arg::GetName() const {
  return "--" + long_opt_;
}

ArgGroup::ArgGroup(std::string name) : name_(std::move(name)) {}

ArgGroup::~ArgGroup() = default;

const Arg* ArgGroup::GetFirstArgSet() const {
  for (const Arg* arg : args_) {
    if (arg->is_set())
      return arg;
  }
  return nullptr;
}

std::string ArgGroup::GetName() const {
  // returns "Group name (--arg-set --arg-set-2)"
  std::string args_set;
  for (const Arg* arg : args_) {
    if (arg->is_set()) {
      args_set.append(" ");
      args_set.append(arg->GetName());
    }
  }
  if (!args_set.empty()) {
    args_set = " (" + args_set.substr(1) + ")";
  }
  return name_ + args_set;
}

ArgOrGroup::~ArgOrGroup() = default;

}  // namespace base
}  // namespace perfetto
