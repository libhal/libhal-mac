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

project(demos LANGUAGES CXX)

find_package(LibhalCMakeUtil REQUIRED)
find_package(libhal REQUIRED)
find_package(libhal-util REQUIRED)
find_package(libhal-mac REQUIRED)
find_package(libhal-expander REQUIRED)

libhal_project_init()

set(DEMOS
    can
    serial
)

foreach(demo IN LISTS DEMOS)
    libhal_add_executable(${demo}
        SOURCES applications/${demo}.cpp
        LINK_LIBRARIES
            libhal::libhal
            libhal::util
            libhal::mac
            libhal::expander
    )
endforeach()
