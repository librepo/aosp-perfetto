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

#include "protos/third_party/pprof/profile.pbzero.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/hash.h"

#include "src/traceconv/pprof_reader.h"

#include <sys/stat.h>

#include <fstream>

namespace perfetto::pprof {

static void read_file(const std::string& filename,
                      uint8_t*& data_out,
                      size_t& len_out) {
  std::ifstream file(filename, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    PERFETTO_FATAL("Unable to open file: %s", filename.c_str());
  }

  len_out = static_cast<size_t>(file.tellg());

  // Move file pointer back to beginning
  file.seekg(0, std::ios::beg);

  data_out = new uint8_t[len_out];

  file.read(reinterpret_cast<char*>(data_out),
            static_cast<std::streamsize>(len_out));

  if (!file) {
    PERFETTO_FATAL("Error reading file.");
  }

  file.close();
}

PprofProfileReader::PprofProfileReader(const PprofProfileReader& other)
    : len_(other.len_) {
  data_ = new uint8_t[len_];
  memcpy(data_, other.data_, len_);
  decoder_ = new third_party::perftools::profiles::pbzero::Profile_Decoder(
      data_, len_);
}

PprofProfileReader::PprofProfileReader(const std::string& path) {
  data_ = nullptr;
  len_ = 0;

  read_file(path, data_, len_);

  decoder_ = new third_party::perftools::profiles::pbzero::Profile_Decoder(
      data_, len_);
}

PprofProfileReader::~PprofProfileReader() {
  delete[] data_;
  delete decoder_;
}

[[nodiscard]] uint64_t PprofProfileReader::get_sample_count() const {
  uint64_t sample_count = 0;
  for (auto iter = decoder_->sample(); iter; ++iter) {
    sample_count++;
  }
  return sample_count;
}

[[nodiscard]] int64_t PprofProfileReader::get_string_index(
    const std::string& string) const {
  int64_t found_string = false;
  uint64_t string_index = 0;
  uint64_t i = 0;
  for (auto iter = decoder_->string_table(); iter; ++iter, ++i) {
    if (auto string_value = *iter; string_value.ToStdString() == string) {
      string_index = i;
      found_string = true;
    }
  }

  if (!found_string) {
    PERFETTO_FATAL("String %s not found in string table", string.c_str());
  }

  return static_cast<int64_t>(string_index);
}

[[nodiscard]] std::string PprofProfileReader::get_string_by_index(
    const uint64_t string_index) const {
  uint64_t i = 0;
  for (auto iter = decoder_->string_table(); iter; ++iter, ++i) {
    if (i == string_index) {
      return (*iter).ToStdString();
    }
  }

  PERFETTO_FATAL("String %" PRIu64 " not found in string table", string_index);
}

[[nodiscard]] uint64_t PprofProfileReader::find_location_id(
    const std::string& function_name) const {
  const int64_t function_string_id = get_string_index(function_name);

  // Find a function based on function_name
  uint64_t function_id = 0;
  bool found_function_id = false;

  for (auto iter = decoder_->function(); iter; ++iter) {
    third_party::perftools::profiles::pbzero::Function_Decoder function_decoder(
        *iter);

    if (function_decoder.name() == function_string_id) {
      function_id = function_decoder.id();
      found_function_id = true;
    }
  }

  if (!found_function_id) {
    PERFETTO_FATAL("Function %s not found", function_name.c_str());
  }

  // Find a location for the function
  for (auto iter = decoder_->location(); iter; ++iter) {
    third_party::perftools::profiles::pbzero::Location_Decoder location_decoder(
        *iter);

    for (auto line_iter = location_decoder.line(); line_iter; ++line_iter) {
      third_party::perftools::profiles::pbzero::Line_Decoder line_decoder(
          *line_iter);

      if (line_decoder.function_id() == function_id) {
        return location_decoder.id();
      }
    }
  }

  PERFETTO_FATAL("Location for function %s not found", function_name.c_str());
}

[[nodiscard]] third_party::perftools::profiles::pbzero::Location_Decoder
PprofProfileReader::find_location(const uint64_t location_id) const {
  for (auto location_iter = decoder_->location(); location_iter;
       ++location_iter) {
    third_party::perftools::profiles::pbzero::Location_Decoder location_decoder(
        *location_iter);

    if (location_decoder.id() != location_id) {
      continue;
    }

    return location_decoder;
  }

  PERFETTO_FATAL("Location with id %" PRIu64 " not found", location_id);
}

[[nodiscard]] third_party::perftools::profiles::pbzero::Function_Decoder
PprofProfileReader::find_function(const uint64_t function_id) const {
  for (auto location_iter = decoder_->function(); location_iter;
       ++location_iter) {
    third_party::perftools::profiles::pbzero::Function_Decoder function_decoder(
        *location_iter);

    if (function_decoder.id() != function_id) {
      continue;
    }

    return function_decoder;
  }

  PERFETTO_FATAL("Function with id %" PRIu64 " not found", function_id);
}

[[nodiscard]] std::vector<std::string>
PprofProfileReader::get_sample_function_names(const Sample& sample) const {
  std::vector<std::string> function_names;
  for (const auto location_id : sample.location_ids) {
    const third_party::perftools::profiles::pbzero::Location_Decoder location =
        find_location(location_id);

    for (auto line_iter = location.line(); line_iter; ++line_iter) {
      third_party::perftools::profiles::pbzero::Line_Decoder line_decoder(
          *line_iter);

      third_party::perftools::profiles::pbzero::Function_Decoder
          function_decoder = find_function(line_decoder.function_id());
      std::string function_name =
          get_string_by_index(static_cast<uint64_t>(function_decoder.name()));
      function_names.push_back(function_name);
    }
  }

  return function_names;
}

[[nodiscard]] std::vector<Sample> PprofProfileReader::get_samples(
    const std::string& last_function_name) const {
  const uint64_t location_id = find_location_id(last_function_name);

  std::vector<Sample> samples;
  for (auto iter = decoder_->sample(); iter; ++iter) {
    third_party::perftools::profiles::pbzero::Sample_Decoder sample_decoder(
        *iter);

    bool parse_error = false;
    auto location_id_iter = sample_decoder.location_id(&parse_error);
    if (!location_id_iter) {
      continue;
    }

    // Get the first location id from the iterator as they are stored inverted
    const uint64_t last_location_id = *location_id_iter;

    if (parse_error) {
      PERFETTO_FATAL("Location ids parsing error");
    }

    if (last_location_id == location_id) {
      bool parsing_error = false;

      Sample sample;
      for (auto value_iter = sample_decoder.value(&parsing_error); value_iter;
           ++value_iter) {
        if (parsing_error) {
          PERFETTO_FATAL("Error when parsing a sample value");
        }

        sample.values.push_back(*value_iter);
      }

      for (auto location_iter = sample_decoder.location_id(&parse_error);
           location_iter; ++location_iter) {
        const auto current_location_id = *location_iter;
        sample.location_ids.push_back(current_location_id);
      }

      samples.push_back(sample);
    }
  }

  return samples;
}

[[nodiscard]] uint64_t PprofProfileReader::get_sample_value_index(
    const std::string& value_name) const {
  bool found_sample_value_index = false;
  const int64_t value_name_string_index = get_string_index(value_name);
  uint64_t sample_value_index = 0;
  uint64_t i = 0;
  for (auto iter = decoder_->sample_type(); iter; ++iter, ++i) {
    third_party::perftools::profiles::pbzero::ValueType_Decoder
        value_type_decoder(*iter);
    if (value_type_decoder.type() == value_name_string_index) {
      sample_value_index = i;
      found_sample_value_index = true;
    }
  }

  if (!found_sample_value_index) {
    PERFETTO_FATAL("Can't find value type with name \"%s\"",
                   value_name.c_str());
  }

  return sample_value_index;
}

[[nodiscard]] int64_t PprofProfileReader::get_samples_value_sum(
    const std::string& last_function_name,
    const std::string& value_name) const {
  int64_t total = 0;
  const auto activity_samples = get_samples(last_function_name);
  const auto value_index = get_sample_value_index(value_name);
  for (auto sample : activity_samples) {
    total += sample.values[value_index];
  }
  return total;
}
}  // namespace perfetto::pprof
