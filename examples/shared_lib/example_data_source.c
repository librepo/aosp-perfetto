#include <string.h>
#include <unistd.h>

#include "perfetto/public/perfetto_c.h"

PERFETTO_DATA_SOURCE(custom);

/*::perfetto::protos::pbzero::TracePacket::kTimestampFieldNumber*/
#define TRACE_PACKET_TIMESTAMP 8
/*::perfetto::protos::pbzero::TracePacket::kForTestingFieldNumber*/
#define TRACE_PACKET_FOR_TESTING 900
/*::perfetto::protos::pbzero::TestEvent::kStrFieldNumber*/
#define TEST_EVENT_STR 1
/*::perfetto::protos::pbzero::TestEvent::kPayloadFieldNumber*/
#define TEST_EVENT_PAYLOAD 5
/*::perfetto::protos::pbzero::TestEvent::TestPayload::kStrFieldNumber*/
#define TEST_EVENT_TEST_PAYLOAD_STR 1

int main() {
  perfetto_init(PERFETTO_BACKEND_SYSTEM);
  PERFETTO_DATA_SOURCE_REGISTER(custom, "com.example.custom_data_source");

  for (;;) {
    PERFETTO_DATA_SOURCE_TRACE(custom, ctx) {
      struct protozero_message_writer writer =
          perfetto_data_source_new_packet(&ctx);
      struct protozero_message buf;
      protozero_message_init(&buf, &writer);

      protozero_message_append_type0_field(&buf, TRACE_PACKET_TIMESTAMP, 42);
      {
        struct protozero_message for_testing;
        protozero_message_begin_nested(&buf, &for_testing,
                                       TRACE_PACKET_FOR_TESTING);

        protozero_message_append_c_str_field(&for_testing, TEST_EVENT_STR,
                                             "This is a long string");
        {
          struct protozero_message payload;
          protozero_message_begin_nested(&for_testing, &payload,
                                         TEST_EVENT_PAYLOAD);

          for (int i = 0; i < 1000; i++) {
            protozero_message_append_c_str_field(
                &payload, TEST_EVENT_TEST_PAYLOAD_STR, "nested");
          }
          protozero_message_end_nested(&for_testing);
        }
        protozero_message_end_nested(&buf);
      }
      perfetto_data_source_finish_packet(&ctx, &buf);
    }
    sleep(1);
  }
}
