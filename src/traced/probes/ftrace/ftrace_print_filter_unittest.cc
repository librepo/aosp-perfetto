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

  EXPECT_TRUE(filter.IsAllowed("word"));
}

TEST(FtracePrintFilterTest, OneRuleMatchesAllows) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("w");
  rule->set_allow(true);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("word"));
}

TEST(FtracePrintFilterTest, OneRuleMatchesDenies) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("w");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("word"));
}

TEST(FtracePrintFilterTest, OneRuleMatchesLongSize) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("w");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("wordverylongsize"));
}

TEST(FtracePrintFilterTest, OneRuleMatchesShortSize) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("w");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("w"));
}

TEST(FtracePrintFilterTest, OneRuleDoesntMatchSize) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("verylongprefix");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("short"));
}

TEST(FtracePrintFilterTest, OneRuleDoesntMatchContent) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("verylongprefix");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("verylongnonmatchingprefix"));
}

TEST(FtracePrintFilterTest, OneRuleWildcard) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix("");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("anything"));
}

TEST(FtracePrintFilterTest, TwoRulesMatchFirst) {
  FtraceConfig::PrintFilter conf;
  {
    auto* rule = conf.add_rules();
    rule->set_prefix("word");
    rule->set_allow(false);
  }
  {
    auto* rule = conf.add_rules();
    rule->set_prefix("doesntmatch");
    rule->set_allow(true);
  }
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("word"));
}

TEST(FtracePrintFilterTest, TwoRulesMatchesSecond) {
  FtraceConfig::PrintFilter conf;
  {
    auto* rule = conf.add_rules();
    rule->set_prefix("doesntmatch");
    rule->set_allow(true);
  }
  {
    auto* rule = conf.add_rules();
    rule->set_prefix("word");
    rule->set_allow(false);
  }
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("word"));
}

// This behavior was different in android T
TEST(FtracePrintFilterTest, ZeroInPrefixContinuesMatching) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  rule->set_prefix(std::string("w\0a", 3));
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  std::string msg("w\0b", 3);

  EXPECT_TRUE(filter.IsAllowed(base::StringView(msg)));
}

TEST(FtracePrintFilterTest, AtraceRuleTypeDoesntMatch) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_type("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("B"));
}

TEST(FtracePrintFilterTest, AtraceRuleNoFirstSlash) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("Cnopipemycounter"));
}

TEST(FtracePrintFilterTest, AtraceRuleNoFirstSlashEnd) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("C"));
}

TEST(FtracePrintFilterTest, AtraceRuleNonIntPid) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("C|badpid|mycounter"));
}

TEST(FtracePrintFilterTest, AtraceRuleEndAfterPid) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("C|111111"));
}

TEST(FtracePrintFilterTest, AtraceRuleNoSecondSlash) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("C|111111Xmycounter"));
}

TEST(FtracePrintFilterTest, AtraceRuleAfterPrefixDoesntMatch) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_TRUE(filter.IsAllowed("C|111111|nomatch"));
}

TEST(FtracePrintFilterTest, AtraceRuleMatches) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix("mycounter");
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  EXPECT_FALSE(filter.IsAllowed("C|111111|mycounter..."));
}

TEST(FtracePrintFilterTest, AtraceRuleMatchesZeroInPrefixContinues) {
  FtraceConfig::PrintFilter conf;
  auto* rule = conf.add_rules();
  auto* atrace = rule->mutable_atrace_msg();
  atrace->set_type("C");
  atrace->set_prefix(std::string("pref\0a", 6));
  rule->set_allow(false);
  FtracePrintFilter filter(conf);

  std::string msg("C|111111|pref\0b", 15);

  EXPECT_TRUE(filter.IsAllowed(base::StringView(msg)));
}

}  // namespace
}  // namespace perfetto
