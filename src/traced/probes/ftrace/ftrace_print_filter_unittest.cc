/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/traced/probes/ftrace/ftrace_print_filter.h"

#include "protos/perfetto/config/ftrace/ftrace_config.gen.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

using perfetto::protos::gen::FtraceConfig;

TEST(FtracePrintFilterTest, EmptyConfigDefaultAllows) {
  FtraceConfig::PrintFilter conf;
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("word", 4));
}

TEST(FtracePrintFilterTest, EmptyDenyAllows) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("");
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("anything", 8));
}

TEST(FtracePrintFilterTest, EmptyAllowDenies) {
  FtraceConfig::PrintFilter conf;
  conf.set_allow_chars("");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("anything", 8));
}

TEST(FtracePrintFilterTest, OneRuleMatchesAllows) {
  FtraceConfig::PrintFilter conf;
  conf.set_allow_chars("A");
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("AXXX", 4));
}

TEST(FtracePrintFilterTest, OneRuleMatchesDenies) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("A");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("AXXX", 4));
}

TEST(FtracePrintFilterTest, OneRuleMatchesLongSize) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("A");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("AXXX", 120));
}

TEST(FtracePrintFilterTest, OneRuleMatchesShortSize) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("A");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("AXXX", 1));
}

TEST(FtracePrintFilterTest, OneRuleDoesntMatchZeroSize) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("A");
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("short", 0));
}

TEST(FtracePrintFilterTest, TwoRulesMatchFirst) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("AB");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("AXXX", 120));
}

TEST(FtracePrintFilterTest, TwoRulesMatchesSecond) {
  FtraceConfig::PrintFilter conf;
  conf.set_deny_chars("AB");
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("BXXX", 120));
}

}  // namespace
}  // namespace perfetto
