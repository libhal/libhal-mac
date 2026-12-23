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

import std;

import hal;
import hal.util;
import hal.mac;

/// Sends a line to a serial port every second and prints what comes back. With
/// a wire from the adapter's TX pin to its RX pin, that's the same line.
int main(int p_argument_count, char const** p_arguments)
{
  using namespace std::chrono_literals;
  using namespace std::string_view_literals;

  if (p_argument_count != 2) {
    std::println("usage: serial <port>, such as /dev/cu.usbserial-0001");
    return 1;
  }

  hal::mac::install_waiter_provider();

  std::array<hal::byte, 1024> receive_buffer{};
  hal::mac::serial port(p_arguments[1], receive_buffer);

  auto const received = port.receive_buffer();
  hal::usize printed = 0;
  while (true) {
    hal::write(port, "Hello from libhal-mac!\n"sv);
    hal::sleep_for(1s);

    auto const count = port.receive_count();
    std::println("Received {} bytes", count - printed);
    while (printed != count) {
      std::print("{}", static_cast<char>(received[printed]));
      printed++;
    }
  }
}
