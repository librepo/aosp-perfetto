#include "src/profiling/common/CpuStatInfo.h"


namespace perfetto {
namespace profiling {

CpuStatInfo::CpuStatInfo() : sysfs_cpu_path_{"/sys/devices/system/cpu"}, dir_{opendir("/sys/devices/system/cpu")}{
}

CpuStatInfo::~CpuStatInfo() {
  if (dir_ != nullptr) {
    closedir(dir_);
  }
}

bool CpuStatInfo::IsBad() {
  return dir_ == nullptr;
}

dirent* CpuStatInfo::ReadEntry() {
  return readdir(dir_);
}

std::string CpuStatInfo::GetSysFsCpuPath(){
 return sysfs_cpu_path_;
}

std::string CpuStatInfo::GetPathForCpuN(char* str){
 return GetSysFsCpuPath()+"/"+str;
}

bool CpuStatInfo::IsOnline(dirent* entry){
 FILE* file;
 bool online = 0;
 std::string s((GetPathForCpuN(entry->d_name)+"/online").c_str());
 if((file = fopen((GetPathForCpuN(entry->d_name)+"/online").c_str(),"r")) == NULL){
    PERFETTO_ELOG("Failed to open %s",s.c_str());
    return 0;
 }
 if(fscanf(file,"%d",&online) == 0){
    PERFETTO_ELOG("Failed to get online status of %s",s.c_str());
    return 0;
 }
 return (online == 1);
}

bool CpuStatInfo::MatchesCpuN(const char* s){
  // The %c trick is to ensure that we have the anchored match "^cpu[0-9]+$".
  // We can't use %*c because the return value is how many were *assigned*.
  unsigned cpu;
  char unused;
  return (sscanf(s, "cpu%u%c", &cpu, &unused) == 1);
}

std::vector<uint32_t> CpuStatInfo::getCpusOnline() {
  // On x86 kernels you can use /proc/cpuinfo for this, but on ARM kernels offline CPUs disappear
  // from there. This method works on both.
  int result = 0,cpu_num = 0;
  dirent* entry;
  while ((entry = this->ReadEntry()) != nullptr) {
    if (entry->d_type == DT_DIR && this->MatchesCpuN(entry->d_name)) {
        sscanf(entry->d_name,"cpu%d",&cpu_num);
        if(this->IsOnline(entry)){
            list_online_cpus.push_back(cpu_num);
        }else if(cpu_num == 0){
            list_online_cpus.push_back(cpu_num);
        }else{
            PERFETTO_ELOG("Failed to get online status of %d",cpu_num);
        }
    }
  }
  std::sort(list_online_cpus.begin(), list_online_cpus.end());
  return list_online_cpus;
}
}  // namespace profiling
}  // namespace perfetto
