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

#include <stdio.h>
#include <stdlib.h>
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

static void* custom_on_setup(PerfettoInstanceIndex inst_id,
                             void* ds_config,
                             size_t ds_config_size,
                             void* user_arg) {
  void* state = malloc(1);
  (void)ds_config;
  (void)ds_config_size;
  printf("On SETUP inst_id: %u, user_arg:%p state:%p\n", inst_id, user_arg,
         state);
  return state;
}

static void custom_on_start(PerfettoInstanceIndex inst_id,
                            void* user_arg,
                            void* inst_ctx) {
  printf("On START inst_id: %u, user_arg:%p, inst_ctx:%p\n", inst_id, user_arg,
         inst_ctx);
}

static int custom_future_stop(void* arg) {
  struct PerfettoDsTypeAsyncStopper* stopper =
      (struct PerfettoDsTypeAsyncStopper*)arg;
  thrd_sleep(&(struct timespec){.tv_sec = 1}, NULL);
  PerfettoDsTypeStopDone(stopper);
  return 0;
}

static void custom_on_stop(PerfettoInstanceIndex inst_id,
                           void* user_arg,
                           void* inst_ctx,
                           struct PerfettoDsTypeOnStopArgs* args) {
  struct PerfettoDsTypeAsyncStopper* stopper =
      PerfettoDsTypeOnStopArgsPostpone(args);
  thrd_t thread_id;
  printf("On STOP inst_id: %u, user_arg:%p, inst_ctx:%p\n", inst_id, user_arg,
         inst_ctx);

  thrd_create(&thread_id, custom_future_stop, stopper);
  thrd_detach(thread_id);
  free(inst_ctx);
}

static void* custom_create_tls(PerfettoInstanceIndex inst_id,
                               struct PerfettoDsTracerImpl* tracer,
                               void* user_arg) {
  void* state = malloc(1);
  printf("Create TLS inst_id:%u, tracer:%p, user_arg:%p state:%p\n", inst_id,
         (void*)tracer, user_arg, state);
  return state;
}

static void* custom_create_incr(PerfettoInstanceIndex inst_id,
                                struct PerfettoDsTracerImpl* tracer,
                                void* user_arg) {
  void* state = malloc(1);
  printf("Create INCR inst_id:%u, tracer:%p, user_arg:%p state:%p\n", inst_id,
         (void*)tracer, user_arg, state);
  return state;
}

static void custom_free(void* c) {
  printf("FREE: %p\n", c);
  free(c);
}

static void custom_flush(void* c) {
  printf("FLUSH: %p\n", c);
}

static struct PerfettoDsTypeCallbacks custom_callbacks = {
    .on_setup_cb = custom_on_setup,
    .on_start_cb = custom_on_start,
    .on_stop_cb = custom_on_stop,
    .on_create_tls_cb = custom_create_tls,
    .on_delete_tls_cb = custom_free,
    .on_create_incr_cb = custom_create_incr,
    .on_delete_incr_cb = custom_free,
    .user_arg = (void*)555,
};

PERFETTO_DS_TYPE(custom);

int main(void) {
  PerfettoProducerInit(PERFETTO_BACKEND_SYSTEM);
  PerfettoDsTypeRegister(&custom, "com.example.custom_data_source",
                         custom_callbacks);

  for (;;) {
    PERFETTO_DS_TYPE_TRACE(custom, ctx) {
      void* tls_state = PerfettoDsTypeGetCustomTls(&custom, &ctx);
      void* incr_state = PerfettoDsTypeGetIncrementalState(&custom, &ctx);
      struct PerfettoPbMsgWriter writer = PerfettoDsTypeTracerNewPacket(&ctx);
      struct PerfettoPbMsg buf;
      printf("TRACING: inst: %d tls_state: %p, incr_state: %p\n",
             ctx.impl.inst_id, tls_state, incr_state);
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

      PerfettoDsTypeTracerFlush(&ctx, custom_flush, (void*)0x777);
      PERFETTO_DS_TYPE_TRACE_BREAK(custom, ctx);
    }
    thrd_sleep(&(struct timespec){.tv_sec = 1}, NULL);
  }
}
