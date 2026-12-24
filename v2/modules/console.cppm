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

export module hal.mac:console;

import std;

import hal;

import :serial;

namespace hal::mac::inline v2 {
/**
 * @brief This program's terminal as a serial port
 *
 * Use it to run code that takes a `hal::serial` on a computer: what the code
 * writes goes to standard output, and what's typed is what it receives. To
 * only print, use `std::println()` instead.
 *
 * Usage:
 *
 * ```cpp
 * std::array<hal::byte, 128> receive_buffer{};
 * hal::mac::console console(receive_buffer);
 * hal::write(console, "Type something, then press enter\n"sv);
 * ```
 *
 * The terminal only hands over input when enter is pressed. A background
 * thread copies it into the receive buffer. Don't also read standard input
 * another way, such as with `std::cin`, because each would get part of it.
 */
export class console final : public hal::serial
{
public:
  /**
   * @brief Use this program's standard input and output as a serial port
   *
   * @param p_receive_buffer - where input goes, the oldest overwritten first.
   * It must outlive the driver and hold at least one byte.
   * @throws hal::argument_out_of_domain - if `p_receive_buffer` is empty
   * @throws hal::io_error - if macOS can't make a pipe
   */
  explicit console(std::span<hal::byte> p_receive_buffer
                   [[clang::lifetimebound]]);

  console(console const&) = delete;
  console& operator=(console const&) = delete;
  console(console&&) = delete;
  console& operator=(console&&) = delete;

private:
  /// Does nothing: a terminal has no baud rate, stop bits or parity
  void driver_configure(settings const& p_settings) override;
  /// @throws hal::io_error - if standard output can't be written to
  void driver_write(mem::scatter_span<hal::byte const> p_data) override;
  hal::circular_span<hal::byte const> driver_receive_buffer() override;
  hal::usize driver_receive_count() override;

  receiver m_receiver;
};
}  // namespace hal::mac::inline v2
