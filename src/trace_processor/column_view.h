#ifndef SRC_TRACE_PROCESSOR_COLUMN_VIEW_H_
#define SRC_TRACE_PROCESSOR_COLUMN_VIEW_H_
#include <deque>
#include <vector>

#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {

enum FilterOp {};
class SqlValue {};
enum Type {
  kInt,
};

class Index {
 public:
  uint32_t Get(uint32_t idx);
};

class ColumnView;

class Comparator {
  ColumnView* view_;
  bool desc_;
};

class IndexBuilder {
 public:
  util::Status Filter(ColumnView* view, FilterOp op, SqlValue value);
  util::Status Sort(ColumnView* view, bool desc);
  Index Build();

 private:
  Index index_;
  std::vector<Comparator> comparator_;
};

class ColumnView {
 public:
  ColumnView();

  SqlValue ValueAt(uint32_t idx);

 private:
  Type type_;
};

template <typename T>
class NumericColumn {
 public:
  // Move only.

  T Get(uint32_t idx) { return data_[idx]; }

  void Append(T val) { data_.push_back(val); }

  void Set(uint32_t idx, T val) { data_[idx] = val; }

 private:
  std::deque<T> data_;
};

template <typename T>
class NumericColumnView : ColumnView {
 public:
  NumericColumnView(NumericColumn<T>*, Index);
  // Move only.

  T Get(uint32_t idx) { return column_->Get(index_.Get(idx)); }

 private:
  NumericColumn<T>* column_;
  Index index_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_COLUMN_VIEW_H_
