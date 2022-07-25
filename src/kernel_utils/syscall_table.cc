#include "src/kernel_utils/syscall_table.h"

#include <sys/utsname.h>

#include "src/kernel_utils/syscalls_aarch32.h"
#include "src/kernel_utils/syscalls_aarch64.h"
#include "src/kernel_utils/syscalls_armeabi.h"
#include "src/kernel_utils/syscalls_x86.h"
#include "src/kernel_utils/syscalls_x86_64.h"

namespace perfetto {
namespace {
template <typename T>
constexpr size_t GetSyscalls(const T&) {
  static_assert(std::extent<T>::value <= kMaxSyscalls,
                "kMaxSyscalls too small");
  return std::extent<T>::value;
}

inline const char* const* GetSyscallTable(Architecture arch,
                                          size_t* num_syscalls) {
  static const char* kSyscalls_Unknown[] = {nullptr};

  switch (arch) {
    case kArmEabi:
      *num_syscalls = GetSyscalls(kSyscalls_ArmEabi);
      return &kSyscalls_ArmEabi[0];
    case kAarch32:
      *num_syscalls = GetSyscalls(kSyscalls_Aarch32);
      return &kSyscalls_Aarch32[0];
    case kAarch64:
      *num_syscalls = GetSyscalls(kSyscalls_Aarch64);
      return &kSyscalls_Aarch64[0];
    case kX86_64:
      *num_syscalls = GetSyscalls(kSyscalls_x86_64);
      return &kSyscalls_x86_64[0];
    case kX86:
      *num_syscalls = GetSyscalls(kSyscalls_x86);
      return &kSyscalls_x86[0];
    case kUnknown:
      *num_syscalls = 0;
      return &kSyscalls_Unknown[0];
  }
}
}  // namespace

SyscallTable::SyscallTable(Architecture arch) {
  syscall_table_ = GetSyscallTable(arch, &syscall_count_);
}

Architecture SyscallTable::ArchFromString(base::StringView machine) {
  if (machine == "aarch64") {
    return kAarch64;
  } else if (machine == "armv8l") {
    return kArmEabi;
  } else if (machine == "armv7l") {
    return kAarch32;
  } else if (machine == "x86_64") {
    return kX86_64;
  } else if (machine == "i686") {
    return kX86;
  } else {
    return kUnknown;
  }
}

std::unique_ptr<SyscallTable> SyscallTable::FromCurrentArch() {
  struct utsname uname_info;
  Architecture arch = kUnknown;
  if (uname(&uname_info) == 0) {
    arch = ArchFromString(uname_info.machine);
  }

  return std::unique_ptr<SyscallTable>(new SyscallTable(arch));
}

size_t SyscallTable::GetByName(const std::string& name) const {
  for (size_t i = 0; i < syscall_count_; i++) {
    if (name == syscall_table_[i]) {
      return i;
    }
  }
  return end();
}

const char* SyscallTable::GetById(size_t id) const {
  if (id < syscall_count_) {
    return syscall_table_[id];
  }
  return nullptr;
}
}  // namespace perfetto
