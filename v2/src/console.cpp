// Copyright 2026 Khalil Estell and the libhal contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

module;

#include <cstdio>

#include <unistd.h>

module hal.mac;

import std;

import hal;

import :console;

namespace hal::mac::inline v2 {
console::console(std::span<hal::byte> p_receive_buffer)
  : m_receiver(STDIN_FILENO, p_receive_buffer)
{
  if (p_receive_buffer.empty()) {
    throw hal::argument_out_of_domain(this);
  }
  m_receiver.start();
}

void console::driver_configure(settings const&)
{
}

void console::driver_write(mem::scatter_span<hal::byte const> p_data)
{
  // Through stdout, so that the output stays in order with std::print()
  for (auto const data : p_data.spans()) {
    if (std::fwrite(data.data(), 1, data.size(), stdout) != data.size()) {
      throw hal::io_error(this);
    }
  }
  if (std::fflush(stdout) != 0) {
    throw hal::io_error(this);
  }
}

hal::circular_span<hal::byte const> console::driver_receive_buffer()
{
  return m_receiver.buffer();
}

hal::usize console::driver_receive_count()
{
  return m_receiver.count();
}
}  // namespace hal::mac::inline v2
