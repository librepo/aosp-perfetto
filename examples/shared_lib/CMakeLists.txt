# Copyright (C) 2020 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.13)
project(perfetto-sdk-example)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads)

# Define a shared library for Perfetto. In this example, we expect the SDK
# (perfetto.cc and perfetto.h, and the perfetto/public/ directory) to live in
# the top level sdk/ directory.
include_directories(../../sdk)
add_library(perfetto SHARED ../../sdk/perfetto.cc)
set_target_properties(perfetto PROPERTIES CXX_VISIBILITY_PRESET hidden)
target_compile_definitions(perfetto PUBLIC PERFETTO_SHLIB_SDK_ENABLE_EXPORT=1)

# On Android we also need the logging library.
if (ANDROID)
  target_link_libraries(perfetto log)
endif (ANDROID)

if (WIN32)
  # The perfetto library contains many symbols, so it needs the big object
  # format.
  target_compile_options(perfetto PRIVATE "/bigobj")
  # Disable legacy features in windows.h.
  add_definitions(-DWIN32_LEAN_AND_MEAN -DNOMINMAX)
  # On Windows we should link to WinSock2.
  target_link_libraries(perfetto ws2_32)
endif (WIN32)

# Enable standards-compliant mode when using the Visual Studio compiler.
if (MSVC)
  target_compile_options(perfetto PRIVATE "/permissive-")
endif (MSVC)

# Link the library to the main executables.
add_executable(example_shlib_data_source example_shlib_data_source.c)
add_executable(example_shlib_track_event example_shlib_track_event.c)

target_link_libraries(example_shlib_data_source perfetto
                      ${CMAKE_THREAD_LIBS_INIT})
target_link_libraries(example_shlib_track_event perfetto
                      ${CMAKE_THREAD_LIBS_INIT})

