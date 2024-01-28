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

#ifndef SRC_BASE_ARGPARSER_ARGPARSER_H_
#define SRC_BASE_ARGPARSER_ARGPARSER_H_

#include <stdint.h>
#include <stdio.h>

#include <functional>
#include <initializer_list>
#include <list>
#include <optional>
#include <string>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace base {

class Arg;
class ArgGroup;
class ArgOrGroup;
class ArgHelpSection;

class ArgHelpSection {
 private:
  friend class ArgParser;
  explicit ArgHelpSection(const char* name) : name_(name) {}
  const char* name_;
};

// Used for non-option args (e.g. ./perfetto sched wm am)
class PositionalArgs {
 public:
  using ListType = std::list<std::string>;
  using const_iterator = ListType::const_iterator;
  using value_type = ListType::value_type;
  PositionalArgs() = default;

  const_iterator begin() const { return args_.begin(); }
  const_iterator end() const { return args_.end(); }
  bool empty() const { return args_.empty(); }

 private:
  friend class ArgParser;
  PositionalArgs(const PositionalArgs&) = delete;
  PositionalArgs& operator=(const PositionalArgs&) = delete;

  std::list<std::string> args_;
};

// All const char* args are expected to be long-lived static strings.
class ArgParser {
 public:
  ArgParser();

  // Parses the cmdline and fills in is_set() and value() and other state
  // on the args created with Add(). In case of failure prints errors on
  // stdout.
  // Returns true if all arguments were passed succesfully, false otherwise.
  bool Parse(int argc, char** argv);

  // Adds an argument. Further settings can be tweaked by invoking methods on
  // the returned object: p.Add("--foo").Help("...").StringArgRequired();
  Arg& Add(const char* long_opt, char short_opt = '\0');

  PositionalArgs& AddPositionalArgs();

  // Adds an argument group. Groups can be used to define mutually exclusion
  // constraints between two groups of options. A group is associated to an
  // argument by doing arg.Group(group).
  // The `name` argument is used only when printing error messages.
  // Example:
  //   auto& grp1 = p.AddGroup("file options");
  //   auto& arg1 = p.Add("--file-path").Group(grp1);
  //   auto& arg2 = p.Add("--save-file").Group(grp1).Requires(arg1);
  //   auto& arg3 = p.Add("--print-to-stdout")
  //   p.MutuallyExclusive({grp1, arg3});
  // Will cause a parser failure is mixing --print-to-stout with the other two.
  ArgGroup& AddGroup(const char* name);

  // Defines a grouping section for the --help message. This affects only the
  // generation of the help message and has no other functional semantics.
  // Help sections don't have to be added upfront and can be inferred from the
  // .HelpGroup(xxx) of each argument. However, defining help sections upfront
  // enforces ordering: sections are printed in the order they are seen.
  // AddHelpSection() allows to see sections in the desired order, rather than
  // in the order of the Add() calls.
  ArgHelpSection& AddHelpSection(const char*);

  // Defines a mutually exclusive constraint between args or groups (including
  // a mixture of the two).
  // If more than one entry in the set is active, the parser will fail.
  // MutuallyExclusive() can be called several times to define different
  // constraints, e.g.:
  //   auto& save1 = p.Add("--save-to-file");
  //   auto& save2 = p.Add("--save-to-network");
  //   auto& input1 = p.Add("--input-is-utf8");
  //   auto& input2 = p.Add("--input-is-ascii");
  //   p.MutuallyExclusive({save1, save2});
  //   p.MutuallyExclusive({input1, input2});
  ArgParser& MutuallyExclusive(
      std::initializer_list<std::reference_wrapper<const ArgOrGroup>>);

  void SetOutStreamForTesting(FILE* stream) { out_stream_ = stream; }
  void SuppressHelpForTesting(bool val) { suppress_help_for_testing_ = val; }

 private:
  ArgParser(const ArgParser&) = delete;
  ArgParser& operator=(const ArgParser&) = delete;

  bool PrintUsage(bool ret, const char* extra_msg = nullptr, ...)
      PERFETTO_PRINTF_FORMAT(3, 4);

  FILE* out_stream_ = stdout;
  bool suppress_help_for_testing_ = false;
  std::list<Arg> args_;                      // Needs stable pointers.
  std::list<ArgGroup> groups_;               // Needs stable pointers.
  std::list<ArgHelpSection> help_sections_;  // Needs stable pointers
  std::list<std::list<const ArgOrGroup*>> mutexes_;
  std::optional<PositionalArgs> positional_args_;
};

// Base class of Arg and ArgGroup. Used to handle dependencies
// between args/groups and mutual exclusions.
class ArgOrGroup {
 protected:
  virtual ~ArgOrGroup();
  friend class ArgParser;

  // For groups: returns the first argument set if any; nullptr otherwise.
  // For args: returns the object itself, if set; nullptr if not set.
  virtual const Arg* GetFirstArgSet() const = 0;
  virtual std::string GetName() const = 0;
};

class ArgGroup : public ArgOrGroup {
 public:
  explicit ArgGroup(const char* name);
  ~ArgGroup() override;

 private:
  friend class ArgParser;
  friend class Arg;
  ArgGroup(const ArgGroup&) = delete;
  ArgGroup& operator=(const ArgGroup&) = delete;

  const Arg* GetFirstArgSet() const override;
  std::string GetName() const override;

  const char* name_;
  std::list<const Arg*> args_;
};

class Arg : public ArgOrGroup {
 public:
  explicit Arg(const char* long_opt, char short_opt, ArgHelpSection&);
  ~Arg() override;

  enum ArgType {
    NO_ARG = 0,
    STRING_ARG,
    INT_ARG,
  };

  // -----------------------------------------------------------
  // These methods can be called only before parsing the cmdline
  // to build up the argument list.
  // -----------------------------------------------------------
  Arg& Help(const char* description) {
    description_ = description;
    return *this;
  }

  Arg& Help(const char* metavar, const char* description) {
    metavar_ = metavar;
    description_ = description;
    return *this;
  }

  Arg& HelpSection(ArgHelpSection& section) {
    help_section_ = &section;
    return *this;
  }

  // The argument requires a string value.
  Arg& StringArgRequired() {
    arg_ = STRING_ARG;
    return *this;
  }

  Arg& NumericArgRequired() {
    arg_ = INT_ARG;
    return *this;
  }

  // The argument is valid only if the `dependency` is passed.
  // e.g., --wait requires --background.
  Arg& Requires(ArgOrGroup& dep) {
    deps_.emplace_back(&dep);
    return *this;
  }

  Arg& Group(ArgGroup& group) {
    PERFETTO_CHECK(!group_);
    group.args_.emplace_back(this);
    group_ = &group;
    return *this;
  }

  // -----------------------------------------------------------
  // Methods below can be called only after parsing the cmdline.
  // -----------------------------------------------------------

  bool is_set() const { return value_.is_set_; }
  explicit operator bool() const { return is_set(); }

  const std::string& value() const { return value_.str_val_; }
  const std::optional<int64_t>& int_value() const { return value_.int_val_; }

 private:
  friend class ArgParser;
  friend class ArgGroup;
  Arg(const Arg&) = delete;
  Arg& operator=(const Arg&) = delete;

  const Arg* GetFirstArgSet() const override;
  std::string GetName() const override;

  // The fields below are set in the setup phase when building the cmdline args.
  ArgType arg_ = NO_ARG;
  const char* long_opt_;
  char short_opt_ = '\0';
  const char* metavar_ = nullptr;
  const char* description_ = nullptr;
  ArgHelpSection* help_section_ = nullptr;
  std::list<const ArgOrGroup*> deps_;
  ArgGroup* group_ = nullptr;

  // The fields below are set by ArgParser::Parse().
  struct ParsedValue {
    bool is_set_ = false;
    std::string str_val_;
    std::optional<int64_t> int_val_;
  };
  ParsedValue value_;
};

}  // namespace base
}  // namespace perfetto

#endif  // SRC_BASE_ARGPARSER_ARGPARSER_H_
