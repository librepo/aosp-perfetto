#ifndef SRC_PROFILING_COMMON_CPU_STAT_INFO_H_
#define SRC_PROFILING_COMMON_CPU_STAT_INFO_H_

#include<iostream>
#include <dirent.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <algorithm>
#include "perfetto/base/logging.h"

namespace perfetto {
namespace profiling {

class CpuStatInfo{
  public:

    explicit CpuStatInfo();

    ~ CpuStatInfo();

    bool IsBad();

    dirent* ReadEntry();

    std::string GetSysFsCpuPath();

    std::string GetPathForCpuN(char* str);

    bool IsOnline(dirent* entry);

    bool MatchesCpuN(const char* s);

    std::vector<uint32_t> getCpusOnline();

 private:
  DIR* dir_;
  std::string sysfs_cpu_path_;
  std::vector<uint32_t> list_online_cpus;

};
}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_COMMON_CPU_STAT_INFO_H_
