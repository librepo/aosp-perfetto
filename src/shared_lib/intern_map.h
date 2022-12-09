#ifndef SRC_SHARED_LIB_INTERN_MAP_H_
#define SRC_SHARED_LIB_INTERN_MAP_H_

#include <unordered_map>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/public/fnv1a.h"

namespace perfetto {

class InternMap {
 public:
  InternMap();
  ~InternMap();
  uint64_t Find(int32_t type, const void* value, size_t value_size);
  uint64_t Insert(int32_t type, const void* value, size_t value_size);

 private:
  class Key {
   public:
    static Key NonOwning(int32_t type, const void* value, size_t value_size) {
      Key key;
      key.type_ = type;
      key.val_inline_ = false;
      key.value_ = value;
      key.value_size_ = value_size;
      return key;
    }
    static Key Owning(int32_t type, const void* value, size_t value_size) {
      Key key;
      key.type_ = type;
      key.value_size_ = value_size;
      if (value_size < sizeof(value_buf_)) {
        key.val_inline_ = true;
        memcpy(key.value_buf_, value, value_size);
      } else {
        key.val_inline_ = false;
        void* newvalue = new char[value_size];
        memcpy(newvalue, value, value_size);
        key.value_ = newvalue;
      }
      return key;
    }
    Key(const Key&) = delete;
    Key(Key&&) = default;
    bool operator==(const Key& other) const {
      if (type_ != other.type_) {
        return false;
      }
      if (value_size_ != other.value_size_) {
        return false;
      }
      return memcmp(value(), other.value(), value_size_) == 0;
    }
    const void* value() const {
      if (val_inline_) {
        return &value_buf_;
      }
      return value_;
    }
    const void* non_inline_value() const {
      if (val_inline_) {
        return nullptr;
      }
      return value_;
    }
    struct Hash {
      size_t operator()(const Key& obj) const {
        return std::hash<int32_t>()(obj.type_) ^
               std::hash<size_t>()(obj.value_size_) ^
               static_cast<size_t>(PerfettoFnv1a(obj.value(), obj.value_size_));
      }
    };

   private:
    Key() = default;
    int32_t type_;
    bool val_inline_;
    size_t value_size_;
    union {
      const void* value_;
      char value_buf_[sizeof(uint64_t)];
    };
  };

  std::unordered_map<Key, uint64_t, Key::Hash> map_;
  base::FlatHashMap<int32_t, uint64_t> last_iid_by_type_;
};

}  // namespace perfetto

#endif  // SRC_SHARED_LIB_INTERN_MAP_H_
