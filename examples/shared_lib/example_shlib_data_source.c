/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include <unistd.h>

#include "perfetto/public/abi/producer.h"
#include "perfetto/public/data_source.h"

PERFETTO_DS_TYPE(custom);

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
  perfetto_producer_init(PERFETTO_BACKEND_SYSTEM);
  perfetto_ds_type_register(&custom, "com.example.custom_data_source");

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
