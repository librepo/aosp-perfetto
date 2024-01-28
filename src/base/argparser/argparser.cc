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

#include <stdarg.h>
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
  short_options.reserve(args_.size() * 2);  // * 2: Some opts need trailing ':'.
  base::FlatHashMap<int, Arg*> getopt_keys;
  int last_key = 1000;
  for (auto& arg : args_) {
    int key = arg.short_opt_ ? static_cast<int>(arg.short_opt_) : ++last_key;
    getopt_keys.Insert(key, &arg);
    long_options.emplace_back(
        option{arg.long_opt_,
               arg.arg_ == Arg::NO_ARG ? no_argument : required_argument,
               nullptr, key});
    if (arg.short_opt_ != '\0') {
      short_options.append(1, arg.short_opt_);
      if (arg.arg_ != Arg::NO_ARG)
        short_options.append(1, ':');
    }
  }                                                           // for (args_)
  long_options.emplace_back(option{nullptr, 0, nullptr, 0});  // getopt EOF.

  if (argc <= 1)
    return PrintUsage(false);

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
      return PrintUsage(true);

    Arg** it = getopt_keys.Find(option);
    if (it == nullptr)
      return PrintUsage(false);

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
          return PrintUsage(false, "--%s must be an number", arg.long_opt_);
        arg.value_.int_val_ = n.value();
        break;
    }
  }

  for (int i = optind; i < argc; i++) {
    if (!positional_args_.has_value()) {
      return PrintUsage(false, "Unexpected positional argument: %s", argv[i]);
    }
    positional_args_->args_.emplace_back(argv[i]);
  }

  // Check deps.
  for (auto& arg : args_) {
    if (!arg.is_set())
      continue;
    for (auto* dep : arg.deps_) {
      if (!dep->GetFirstArgSet()) {
        return PrintUsage(false, "Option %s requires %s", arg.GetName().c_str(),
                          dep->GetName().c_str());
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
        return PrintUsage(false, "%s and %s are mutually exclusive",
                          arg_or_group->GetName().c_str(),
                          other->GetName().c_str());
      }
      other = arg_or_group;
    }
  }  // for (mutexes_)

  return true;
}

Arg& ArgParser::Add(const char* long_opt, char short_opt) {
  PERFETTO_CHECK(strlen(long_opt) > 2 && long_opt[0] == '-' &&
                 long_opt[1] == '-');
  args_.emplace_back(&long_opt[2], short_opt, help_sections_.front());
  return args_.back();
}

PositionalArgs& ArgParser::AddPositionalArgs() {
  const bool AddPositionalArgs_already_called = positional_args_.has_value();
  PERFETTO_CHECK(!AddPositionalArgs_already_called);
  positional_args_.emplace();
  return *positional_args_;
}

ArgGroup& ArgParser::AddGroup(const char* name) {
  groups_.emplace_back(name);
  return groups_.back();
}

ArgHelpSection& ArgParser::AddHelpSection(const char* name) {
  help_sections_.emplace_back(ArgHelpSection(name));
  return help_sections_.back();
}

ArgParser& ArgParser::MutuallyExclusive(
    std::initializer_list<std::reference_wrapper<const ArgOrGroup>> opts) {
  mutexes_.emplace_back();
  for (const ArgOrGroup& arg : opts)
    mutexes_.back().emplace_back(&arg);
  return *this;
}

bool ArgParser::PrintUsage(bool ret, const char* extra_msg, ...) {
  static constexpr int kOptColSize = 31;
  static constexpr int kMaxCols = 80;

  // Prints the text in `src` wrapping every kMaxCols. `col` is the starting
  // position for the first line (i.e. the length of the  " --cmd (padding)  "
  // prefix emitted by the logic below in for (const Arg& arg : args_).
  // Rules for word wrapping:
  // - Don't split words. Wrap only upon space or newline boundaries.
  // - Respect newlines.
  // - A long word with no spaces can exceed kMaxCols. This is important to
  //   keep URLs clickable in the terminal.
  // Example output:
  //  --wrap-newlines=METAVAR      This text has
  //                               a new line
  //  --wrap-longurl               For more details see
  //                               http://perfetto.dev/1234567890/1234567890/...
  //  --wrap-long                  This is a
  //                               looooooooooooooooooooooooooooooooooooooooo...
  //                               description of the command
  auto print_with_whole_wordwrap = [&](const char* src, int col) {
    // `start` points to the beginning of the substring not printed yet.
    const char* start = src;

    // `end_of_last_word` is always >= `start` and points to the latest blank
    // space (\n or ' ') or the null terminator.
    const char* end_of_last_word = src;

    // At any point in time:
    // src <= start <= end_of_last_word <= c (current char).
    for (const char* c = src;; ++c) {
      if (*c == ' ' || *c == '\n' || *c == '\0') {
        end_of_last_word = c;
      }
      bool commit_prev_words = ++col >= kMaxCols || *c == '\n' || *c == '\0';
      if (commit_prev_words) {
        PERFETTO_DCHECK(end_of_last_word >= start && end_of_last_word <= c);
        int uncommitted_size = static_cast<int>(end_of_last_word - start);

        // uncommitted_size could be 0 if we are in the middle of a very long
        // word which is > kMaxCols long. If 0 it means that all the previous
        // words have been committed and we should just keep counting for the
        // current word.
        if (uncommitted_size <= 0)
          continue;

        fprintf(out_stream_, "%.*s\n", uncommitted_size, start);
        if (*c == '\0')
          break;

        end_of_last_word = start = end_of_last_word + 1;

        // Indent the next line.
        fprintf(out_stream_, "%*c", kOptColSize, ' ');
        col = kOptColSize + static_cast<int>(c - start);
      }
    }
  };  // print_with_whole_wordwrap()

  if (!suppress_help_for_testing_) {
    fprintf(out_stream_, "Usage:\n");
    for (const ArgHelpSection& help_section : help_sections_) {
      PERFETTO_DCHECK(help_section.name_);  // Must always be non-null.
      if (*help_section.name_)
        fprintf(out_stream_, "\n%s:\n", help_section.name_);

      for (const Arg& arg : args_) {
        PERFETTO_DCHECK(arg.help_section_);  // Must always be non-null.
        if (arg.help_section_ != &help_section)
          continue;
        int col = fprintf(out_stream_, "  --%s", arg.long_opt_);
        if (arg.metavar_)
          col += fprintf(out_stream_, "=%s", arg.metavar_);
        if (arg.short_opt_)
          col += fprintf(out_stream_, " -%c", arg.short_opt_);
        if (arg.description_) {
          // Ensure all the descriptions are indented.
          col +=
              fprintf(out_stream_, "%*c", std::max(kOptColSize - col, 1), ' ');
          print_with_whole_wordwrap(arg.description_, col);
        } else {
          fprintf(out_stream_, "\n");
        }
      }  // for (arg)
    }    // for (help_group)
  }
  if (extra_msg) {
    fprintf(out_stream_, "ERROR: ");
    va_list args;
    va_start(args, extra_msg);
    vfprintf(out_stream_, extra_msg, args);
    va_end(args);
    fprintf(out_stream_, "\n");
  }
  fflush(out_stream_);
  return ret;
}

Arg::Arg(const char* lopt, char sopt, ArgHelpSection& help_section)
    : long_opt_(lopt), short_opt_(sopt), help_section_(&help_section) {}

Arg::~Arg() = default;

const Arg* Arg::GetFirstArgSet() const {
  return is_set() ? this : nullptr;
}

std::string Arg::GetName() const {
  return "--" + std::string(long_opt_);
}

ArgGroup::ArgGroup(const char* name) : name_(name) {}

ArgGroup::~ArgGroup() = default;

const Arg* ArgGroup::GetFirstArgSet() const {
  for (const Arg* arg : args_) {
    if (arg->is_set())
      return arg;
  }
  return nullptr;
}

std::string ArgGroup::GetName() const {
  // Returns "Group name (--arg-set --arg-set-2)".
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
