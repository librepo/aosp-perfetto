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

#include <threads.h>
#include <time.h>

#include "perfetto/public/abi/producer.h"
#include "perfetto/public/data_source.h"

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

PERFETTO_DS_TYPE(custom);

int main(void) {
  PerfettoProducerInit(PERFETTO_BACKEND_SYSTEM);
  PerfettoDsTypeRegister(&custom, "com.example.custom_data_source",
                         PerfettoDsTypeNoCallbacks());

  for (;;) {
    PERFETTO_DS_TYPE_TRACE(custom, ctx) {
      struct PerfettoPbMsgWriter writer = PerfettoDsTypeTracerNewPacket(&ctx);
      struct PerfettoPbMsg buf;
      PerfettoPbMsgInit(&buf, &writer);

      PerfettoPbMsgAppendType0Field(&buf, TRACE_PACKET_TIMESTAMP, 42);
      {
        struct PerfettoPbMsg for_testing;
        PerfettoPbMsgBeginNested(&buf, &for_testing, TRACE_PACKET_FOR_TESTING);

        PerfettoPbMsgAppendCStrField(&for_testing, TEST_EVENT_STR,
                                     "This is a long string");
        {
          struct PerfettoPbMsg payload;
          PerfettoPbMsgBeginNested(&for_testing, &payload, TEST_EVENT_PAYLOAD);

          for (int i = 0; i < 1000; i++) {
            PerfettoPbMsgAppendCStrField(&payload, TEST_EVENT_TEST_PAYLOAD_STR,
                                         "nested");
          }
          PerfettoPbMsgEndNested(&for_testing);
        }
        PerfettoPbMsgEndNested(&buf);
      }
      PerfettoDsTypeTracerFinishPacket(&ctx, &buf);
    }
    thrd_sleep(&(struct timespec){.tv_sec = 1}, NULL);
  }
}
