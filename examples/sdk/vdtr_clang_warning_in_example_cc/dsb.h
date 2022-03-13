#pragma once

#include <memory>

class DataSourceBase {
 public:
  DataSourceBase() = default;
  virtual ~DataSourceBase();
  virtual void OnSetup();
};

template <typename DataSourceType>
class DataSource : public DataSourceBase {
 public:
  DataSource() = default;
  virtual ~DataSource() = default;
  static void F() {
    std::unique_ptr<DataSourceBase> p(new DataSourceType());
    (void)p;
  }
};

struct TrackEvent : public DataSource<TrackEvent> {};

struct TrackEvent2 : public DataSource<TrackEvent2> {
  virtual ~TrackEvent2();
};
