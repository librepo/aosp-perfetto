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

#ifndef SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_
#define SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace perfetto::trace_redaction {

class Timeline {
 public:
  class Row {
   public:
    static constexpr int32_t kUndefinedUid = -1;

    Row(int32_t pid,
        int32_t ppid,
        int32_t uid,
        std::string name,
        uint64_t start,
        std::optional<uint64_t> end);

    /**
     * The Linux pid referenced by this row during `start()` and `end()`.
     * @return The Linux pid reference by this row.
     */
    [[nodiscard]] constexpr int32_t pid() const { return pid_; }

    /**
     * The parent pid for this row's Linux pid during `start()` and `end()`.
     * @return The Linux ppid reference by this row.
     */
    [[nodiscard]] constexpr int32_t ppid() const { return ppid_; }

    [[nodiscard]] constexpr int32_t uid() const { return uid_; }

    [[nodiscard]] const std::string& name() const { return name_; }

    /**
     * The start of the pid's lifespan.
     *
     * @return Start of the pid's lifespan. If `pid` existed before the trace
     * started, `start()` will return the timestamp of its first occurrence.
     */
    [[nodiscard]] constexpr uint64_t start() const { return start_; }

    /**
     * The end of the pid's lifespan.
     *
     * @return End of the pid's lifespan. When `std::optional` the pid ended
     * after the trace started.
     */
    [[nodiscard]] constexpr std::optional<uint64_t> end() const { return end_; }

   private:
    // Linux can re-used pids, so when using a pid, a point in time should also
    // be used.
    int32_t pid_;

    int32_t ppid_;

    int32_t uid_;

    std::string name_;

    uint64_t start_;

    std::optional<uint64_t> end_;
  };

  Timeline() = default;
  virtual ~Timeline();

  explicit Timeline(std::vector<Row> rows);

  explicit Timeline(std::initializer_list<Row> rows);

  /**
   * Finds row for `pid` that's active at `ts`.
   * @param pid The Linux pid.
   * @param ts The time within the timeline.
   * @return The row active at `ts` and references `pid`.
   */
  [[nodiscard]] std::optional<Row> Find(int32_t pid, uint64_t ts) const;

  /**
   * Gets the number of pids that occurred across the whole trace.
   */
  [[nodiscard]] size_t Count() const { return rows_.size(); }

  [[nodiscard]] std::vector<Row>::const_iterator begin() {
    return rows_.cbegin();
  }

  [[nodiscard]] std::vector<Row>::const_iterator end() { return rows_.cend(); }

 private:
  Timeline(Timeline const&) = default;
  Timeline& operator=(Timeline const&) = default;

  /**
   * Once there is a list of rows, they need to be rearranged and loaded into
   * the index before they can be used.
   */
  void FinishInitialization();

  // Provides a quick look up to the first row with a given pid. This avoids a
  // need for a multi-map.
  std::unordered_map<int32_t, size_t> index_;

  // The series of rows that make-up the timeline. This will be ordered by pid,
  // not time. Even when index_ is used to get the starting point, a linear
  // search will be needed - but the number of rows will nearly always be one.
  std::vector<Row> rows_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_
