#include "src/shared_lib/intern_map.h"

#include <vector>

namespace perfetto {
InternMap::InternMap() = default;

InternMap::~InternMap() {
  std::vector<char*> to_free;
  for (const auto& elem : map_) {
    void* value = const_cast<void*>(elem.first.non_inline_value());
    if (value) {
      to_free.push_back(static_cast<char*>(value));
    }
  }
  map_.clear();
  for (char* value : to_free) {
    delete[] value;
  }
}

uint64_t InternMap::Find(int32_t type, const void* value, size_t value_size) {
  auto it = map_.find(Key::NonOwning(type, value, value_size));
  if (it == map_.end()) {
    return 0;
  }
  return it->second;
}

uint64_t InternMap::Insert(int32_t type, const void* value, size_t value_size) {
  uint64_t iid = ++last_iid_by_type_[type];
  map_.emplace(Key::Owning(type, value, value_size), iid);
  return iid;
}

}  // namespace perfetto
