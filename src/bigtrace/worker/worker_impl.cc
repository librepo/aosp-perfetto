/*
 * Copyright (C) 2024 The Android Open Source Project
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

#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>
#include <json/json.h>

#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/trace_processor/rpc/query_result_serializer.h"
#include "perfetto/trace_processor/read_trace.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/bigtrace/worker/worker_impl.h"

namespace perfetto::bigtrace {
namespace {
grpc::Status GetFromGcsBucket(const std::string& bucket_name,
                              const std::string& bucket_trace_path) {
  // Retrieve access token to use in GET request to GCS
  std::string service_account = "default";
  std::string metadata_domain = "http://metadata.google.internal";
  std::string metadata_path =
      "/computeMetadata/v1/instance/"
      "service-accounts/" +
      service_account + "/token";
  httplib::Headers metadata_headers{{"Metadata-Flavor", "Google"}};
  httplib::Client metadata_client(metadata_domain);
  httplib::Result metadata_response =
      metadata_client.Get(metadata_path, metadata_headers);
  std::string json_string = metadata_response->body;

  // Parse access token from response
  Json::Value json_value;
  Json::Reader json_reader;
  bool parsed_successfully = json_reader.parse(json_string, json_value);
  if (!parsed_successfully) {
    return grpc::Status(grpc::StatusCode::INTERNAL,
                        "Failed to parse GCS access token");
  }
  std::string access_token = json_value["access_token"].asString();

  // Download trace from GCS
  std::string trace_domain = "https://storage.googleapis.com";
  std::string trace_path = "/download/storage/v1/b/" + bucket_name + "/o/" +
                           bucket_trace_path + "?alt=media";
  httplib::Headers trace_headers{{"Authorization", "Bearer " + access_token}};
  httplib::Client trace_client(trace_domain);
  httplib::Result trace_response = trace_client.Get(trace_path, trace_headers);

  if (trace_response->status != httplib::StatusCode::OK_200) {
    return grpc::Status(grpc::StatusCode::INTERNAL,
                        "Failed to download trace: " + trace_response->body);
  }

  std::string trace = trace_response->body;

  PERFETTO_ELOG("%i: %s", trace_response->status, trace.c_str());
  // Write trace to /tmp/trace to be read by TraceProcessor
  std::ofstream file("/tmp/trace", std::ios::binary);
  file << trace;
  file.close();

  return grpc::Status::OK;
}
}  // namespace

grpc::Status WorkerImpl::QueryTrace(
    grpc::ServerContext*,
    const protos::BigtraceQueryTraceArgs* args,
    protos::BigtraceQueryTraceResponse* response) {
  std::string args_trace = args->trace();

  std::vector<std::string> split_args_trace;

  for (base::StringSplitter ss(args_trace, ':'); ss.Next();) {
    split_args_trace.push_back(ss.cur_token());
  }

  // Assume that for gcs, the trace name is given in the format
  // [bucket_name]:[path_to_trace_in_bucket]
  bool is_gcs = split_args_trace.size() == 2;
  // Assume that for local file the trace name is given as the path to the trace
  bool is_local_file = split_args_trace.size() == 1;

  if (!is_gcs && !is_local_file) {
    return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT,
                        "Invalid trace name format");
  }

  std::string file_name;

  if (is_gcs) {
    std::string bucket_name = split_args_trace[0];
    std::string bucket_trace_path = split_args_trace[1];
    grpc::Status status = GetFromGcsBucket(bucket_name, bucket_trace_path);
    if (!status.ok()) {
      return status;
    }
    file_name = "/tmp/trace";
  } else {
    std::string trace_path = split_args_trace[0];
    file_name = trace_path;
  }

  trace_processor::Config config;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);

  base::Status status = trace_processor::ReadTrace(tp.get(), file_name.c_str());

  if (!status.ok()) {
    const std::string& error_message = status.c_message();
    return grpc::Status(grpc::StatusCode::INTERNAL, error_message);
  }
  auto iter = tp->ExecuteQuery(args->sql_query());
  trace_processor::QueryResultSerializer serializer =
      trace_processor::QueryResultSerializer(std::move(iter));

  std::vector<uint8_t> serialized;
  for (bool has_more = true; has_more;) {
    serialized.clear();
    has_more = serializer.Serialize(&serialized);
    response->add_result()->ParseFromArray(serialized.data(),
                                           static_cast<int>(serialized.size()));
  }
  response->set_trace(args->trace());

  return grpc::Status::OK;
}

}  // namespace perfetto::bigtrace
