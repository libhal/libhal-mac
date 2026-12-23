# Copyright 2026 Khalil Estell and the libhal contributors
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 4.5)

project(libhal-mac LANGUAGES CXX)

# libhal cmake utilities from libhal-cmake-util
# Source: https://github.com/libhal/libhal-cmake-util
find_package(LibhalCMakeUtil REQUIRED)

find_package(libhal REQUIRED)
find_package(libhal-util REQUIRED)

libhal_project_init()
libhal_add_library(mac
    MODULES
        modules/hal.mac.cppm
        modules/console.cppm
        modules/serial.cppm
        modules/steady_clock.cppm
        modules/waiter.cppm
    SOURCES
        src/console.cpp
        src/serial.cpp
        src/steady_clock.cpp
        src/waiter.cpp
)

target_link_libraries(mac
    PUBLIC
        libhal::libhal
        libhal::util
)

libhal_apply_compile_options(mac)
libhal_install_library(mac NAMESPACE libhal PACKAGE_NAME libhal-mac)
libhal_add_tests(mac
    TEST_NAMES
        console
        serial
        steady_clock
        waiter
    LINK_LIBRARIES
        libhal::libhal
        libhal::util
    PACKAGES
        libhal
        libhal-util
)
