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
import hal.expander;

namespace {
void print_message(hal::can_message const& p_message)
{
  std::print("Received id: 0x{:X}, length: {}", p_message.id, p_message.length);
  if (p_message.remote_request) {
    std::println(", remote request");
    return;
  }
  std::print(", payload:");
  for (hal::usize i = 0; i < p_message.length; i++) {
    std::print(" {:02X}", p_message.payload[i]);
  }
  std::println("");
}
}  // namespace

/// Uses a CanOpener as this computer's CAN transceiver, on a 1 Mbit/s bus.
/// Sends a message every second, and prints every message that arrives.
int main(int p_argument_count, char const** p_arguments)
{
  using namespace std::chrono_literals;
  using namespace mp_units::si::unit_symbols;

  if (p_argument_count != 2) {
    std::println("usage: can <port>, such as /dev/cu.usbserial-0001");
    return 1;
  }

  hal::mac::install_waiter_provider();

  // A CanOpener's serial port runs at 2 Mbaud. This buffer holds a third of a
  // second of data at that rate.
  static std::array<hal::byte, 65'536> serial_buffer{};
  hal::mac::serial port(
    p_arguments[1], serial_buffer, { .baud_rate = 2 * MHz });

  // Opening the port resets the CanOpener into its bootloader, because DTR is
  // on its reset pin and RTS is on its boot mode pin. Reset it again to start
  // its firmware.
  port.rts(false);
  port.dtr(true);
  hal::sleep_for(100ms);
  port.dtr(false);
  hal::sleep_for(100ms);

  std::array<hal::can_message, 1024> receive_buffer{};
  hal::expander::canusb canusb(port, receive_buffer, 1 * MHz);

  auto const received = canusb.receive_buffer();
  hal::usize printed = 0;
  while (true) {
    canusb.send({ .id = 0x111, .length = 2, .payload = { 0xAB, 0xCD } });
    hal::sleep_for(1s);

    auto const count = canusb.receive_count();
    while (printed != count) {
      print_message(received[printed]);
      printed++;
    }
  }
}
