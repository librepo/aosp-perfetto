#include "perfetto/tracing/output_context.h"
#include <sstream>

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/protozero/static_buffer.h"
#include "perfetto/tracing/debug_annotation.h"
#include "protos/perfetto/trace/perfetto_trace.pb.h"
#include "protos/perfetto/trace/track_event/debug_annotation.gen.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {

namespace {

std::string ToDebugString(const std::string& data) {
  protos::DebugAnnotation result;
  result.ParseFromString(data);
  return result.DebugString();
}

}  // namespace

TEST(OutputContextTest, FlatDictionary_Explicit) {
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> message;
  {
    auto dict = OutputContext::CreateForTest(message.get()).WriteDictionary();
    dict.AddItem("bool").WriteBoolean(true);
    dict.AddItem("double").WriteDouble(0.0);
    dict.AddItem("int").WriteInteger(2014);
    dict.AddItem("string").WriteString("string");
    dict.AddItem("ptr").WritePointer(reinterpret_cast<void*>(0x1234));
  }
  EXPECT_EQ("", ToDebugString(message.SerializeAsString()));
}

TEST(OutputContextTest, FlatDictionary_Short) {
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> message;
  {
    auto dict = OutputContext::CreateForTest(message.get()).WriteDictionary();
    dict.Add("bool", true);
    dict.Add("double", 0.0);
    dict.Add("int", 2014);
    dict.Add("string", "string");
    dict.Add("ptr", reinterpret_cast<void*>(0x1234));
  }
  EXPECT_EQ("", ToDebugString(message.SerializeAsString()));
}

TEST(OutputContextTest, Hierarchy_Explicit) {
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> message;
  {
    auto root_dict =
        OutputContext::CreateForTest(message.get()).WriteDictionary();
    {
      auto array = root_dict.AddItem("a1").WriteArray();
      array.AppendItem().WriteInteger(1);
      array.AppendItem().WriteBoolean(true);
      {
        auto dict = array.AppendItem().WriteDictionary();
        dict.AddItem("i2").WriteInteger(3);
      }
    }
    root_dict.AddItem("b0").WriteBoolean(true);
    root_dict.AddItem("d0").WriteDouble(0.0);
    {
      auto dict1 = root_dict.AddItem("dict1").WriteDictionary();
      {
        auto dict2 = dict1.AddItem("dict2").WriteDictionary();
        dict2.AddItem("b2").WriteBoolean(false);
      }
      dict1.AddItem("i1").WriteInteger(2014);
      dict1.AddItem("s1").WriteString("foo");
    }
    root_dict.AddItem("i0").WriteInteger(2014);
    root_dict.AddItem("s0").WriteString("foo");
  }

  EXPECT_EQ("", ToDebugString(message.SerializeAsString()));
}

TEST(OutputContextTest, Hierarchy_Short) {
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> message;
  {
    auto root_dict =
        OutputContext::CreateForTest(message.get()).WriteDictionary();
    {
      auto array = root_dict.AddArray("a1");
      array.Append(1);
      array.Append(true);
      {
        auto dict = array.AppendDictionary();
        dict.Add("i2", 3);
      }
    }
    root_dict.Add("b0", true);
    root_dict.Add("d0", 0.0);
    {
      auto dict1 = root_dict.AddDictionary("dict1");
      {
        auto dict2 = dict1.AddDictionary("dict2");
        dict2.Add("b2", false);
      }
      dict1.Add("i1", 2014);
      dict1.Add("s1", "foo");
    }
    root_dict.Add("i0", 2014);
    root_dict.Add("s0", "foo");
  }

  EXPECT_EQ("", ToDebugString(message.SerializeAsString()));
}

namespace {

class HasConvertorMember {
 public:
  void ConvertToTraceFormat(OutputContext context) const {
    auto dict = std::move(context).WriteDictionary();
    dict.Add("int", 42);
    dict.Add("bool", false);
  }
};

class HasOstreamOperator {};

std::ostream& operator<<(std::ostream& os, const HasOstreamOperator&) {
  os << "magic!";
  return os;
}

class HasExternalConvertor {};

class HasAllConversionMethods {
 public:
  void ConvertToTraceFormat(OutputContext context) const {
    std::move(context).WriteString("method1");
  }
};

std::ostream& operator<<(std::ostream& os, const HasAllConversionMethods&) {
  os << "method4";
  return os;
}

class NoConversions {};

}  // namespace

template <>
struct TraceFormatTraits<HasExternalConvertor> {
  inline static void Convert(const HasExternalConvertor&,
                             OutputContext context) {
    std::move(context).WriteString("foo");
  }
};

template <>
struct TraceFormatTraits<HasAllConversionMethods> {
  inline static void Convert(const HasAllConversionMethods&,
                             OutputContext context) {
    std::move(context).WriteString("method3");
  }
};

template <class T>
std::string ToString(T&& value) {
  protozero::HeapBuffered<protos::pbzero::DebugAnnotation> message;
  Write(std::forward<T>(value), OutputContext::CreateForTest(message.get()));
  protos::DebugAnnotation annotation;
  annotation.ParseFromString(message.SerializeAsString());
  return annotation.DebugString();
}

TEST(TraceEventArgumentTest, UserDefinedConvertors) {
  HasConvertorMember value1;
  EXPECT_EQ(ToString(value1), "");
  EXPECT_EQ(ToString(&value1), "");

  HasOstreamOperator value2;
  EXPECT_EQ(ToString(value2), "");

  HasExternalConvertor value3;
  EXPECT_EQ(ToString(value2), "");
  EXPECT_EQ(ToString(&value3), "");

  HasAllConversionMethods value4;
  EXPECT_EQ(ToString(value4), "");
  EXPECT_EQ(ToString(&value4), "");

  // Force usage.
  std::stringstream ss;
  ss << value4;
}

}  // namespace perfetto
