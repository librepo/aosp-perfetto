/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/ext/base/subprocess.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

std::string GenLargeString() {
  std::string contents;
  for (int i = 0; i < 4096; i++) {
    contents += "very long text " + std::to_string(i) + "\n";
  }
  // Make sure that |contents| is > the default pipe buffer on Linux (4 pages).
  PERFETTO_DCHECK(contents.size() > 4096 * 4);
  return contents;
}

TEST(SubprocessTest, InvalidPath) {
  Subprocess p("/usr/bin/invalid_1337");
  EXPECT_FALSE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 128);
}

TEST(SubprocessTest, StdoutOnly) {
  Subprocess p("sh", {"-c", "(echo skip_err >&2); echo out_only"});
  p.stdout_mode = Subprocess::kPipe;
  p.stderr_mode = Subprocess::kDevNull;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.output(), "out_only\n");
}

TEST(SubprocessTest, StderrOnly) {
  Subprocess p("sh", {"-c", "(echo err_only >&2); echo skip_out"});
  p.stdout_mode = Subprocess::kDevNull;
  p.stderr_mode = Subprocess::kPipe;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.output(), "err_only\n");
}

TEST(SubprocessTest, BothStdoutAndStderr) {
  Subprocess p("sh", {"-c", "echo out; (echo err >&2); echo out2"});
  p.stdout_mode = Subprocess::kPipe;
  p.stderr_mode = Subprocess::kPipe;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.output(), "out\nerr\nout2\n");
}

TEST(SubprocessTest, BinTrue) {
  Subprocess p("true");
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 0);
}

TEST(SubprocessTest, BinFalse) {
  Subprocess p("false");
  EXPECT_FALSE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 1);
}

TEST(SubprocessTest, Echo) {
  Subprocess p("echo", {"-n", "foobar"});
  p.stdout_mode = Subprocess::kPipe;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 0);
  EXPECT_EQ(p.output(), "foobar");
}

TEST(SubprocessTest, FeedbackLongInput) {
  Subprocess p("cat", {"-"});
  p.stdout_mode = Subprocess::kPipe;
  std::string contents = GenLargeString();
  p.input = contents;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 0);
  EXPECT_EQ(p.output(), contents);
}

TEST(SubprocessTest, CatLargeFile) {
  std::string contents = GenLargeString();
  TempFile tf = TempFile::Create();
  WriteAll(tf.fd(), contents.data(), contents.size());
  FlushFile(tf.fd());

  PERFETTO_LOG("%s", tf.path().c_str());
  Subprocess p("cat", {tf.path().c_str()});
  p.stdout_mode = Subprocess::kPipe;
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.output(), contents);
}

TEST(SubprocessTest, Timeout) {
  Subprocess p("sleep", {"60"});
  p.timeout_ms = 1;
  EXPECT_FALSE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kTimedOut);
}

TEST(SubprocessTest, TimeoutNotHit) {
  Subprocess p("sleep", {"0.01"});
  p.timeout_ms = 100000;
  EXPECT_TRUE(p.Call());
}

TEST(SubprocessTest, TimeoutStopOutput) {
  Subprocess p("sh", {"-c", "while true; do echo stuff; done"});
  p.stdout_mode = Subprocess::kDevNull;
  p.timeout_ms = 10;
  EXPECT_FALSE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kTimedOut);
}

TEST(SubprocessTest, ExitBeforeReadingStdin) {
  // 'sh -c' is to avoid closing stdin (sleep closes it before sleeping).
  Subprocess p("sh", {"-c", "sleep 0.01"});
  p.stdout_mode = Subprocess::kDevNull;
  p.stderr_mode = Subprocess::kDevNull;
  p.input = GenLargeString();
  EXPECT_TRUE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kExited);
  EXPECT_EQ(p.returncode, 0);
}

TEST(SubprocessTest, StdinWriteStall) {
  // 'sh -c' is to avoid closing stdin (sleep closes it before sleeping).
  // This causes a situation where the write on the stdin will stall because
  // nobody reads it and the pipe buffer fills up. In this situation we should
  // still handle the timeout properly.
  Subprocess p("sh", {"-c", "sleep 10"});
  p.stdout_mode = Subprocess::kDevNull;
  p.stderr_mode = Subprocess::kDevNull;
  p.timeout_ms = 10;
  p.input = GenLargeString();
  EXPECT_FALSE(p.Call());
  EXPECT_EQ(p.status, Subprocess::kTimedOut);
}

}  // namespace
}  // namespace base
}  // namespace perfetto
