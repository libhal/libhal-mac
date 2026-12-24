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

export module hal.mac:serial;

import std;

import hal;

namespace hal::mac::inline v2 {
/// Owns an open file, and closes it when destroyed
class open_file
{
public:
  /// @param p_descriptor - the open file, from open()
  explicit open_file(int p_descriptor);
  open_file(open_file const&) = delete;
  open_file& operator=(open_file const&) = delete;
  open_file(open_file&&) = delete;
  open_file& operator=(open_file&&) = delete;
  ~open_file();

  /// The open file, for calls such as read()
  [[nodiscard]] int descriptor() const;

private:
  int m_descriptor;
};

/// Copies what an open file receives into a circular buffer, on a thread of
/// its own
class receiver
{
public:
  /**
   * @brief Get ready to receive. Call `start()` to begin.
   *
   * @param p_descriptor - the file to read from
   * @param p_buffer - where the data goes. It must hold at least one byte.
   * @throws hal::io_error - if macOS can't make a pipe
   */
  receiver(int p_descriptor,
           std::span<hal::byte> p_buffer [[clang::lifetimebound]]);
  receiver(receiver const&) = delete;
  receiver& operator=(receiver const&) = delete;
  receiver(receiver&&) = delete;
  receiver& operator=(receiver&&) = delete;
  /// Stops the thread
  ~receiver();

  /// Start the thread. It runs until this object is destroyed, or until the
  /// file has no more data to give, such as when an adapter is unplugged.
  void start();
  /// Where the received data is
  [[nodiscard]] hal::circular_span<hal::byte const> buffer() const;
  /// How many bytes have been received
  [[nodiscard]] hal::usize count() const;
  /// Set how long the port must be quiet to count as idle
  void idle_time(std::chrono::microseconds p_time);
  /**
   * @brief Call a callback from the thread when data arrives
   *
   * @return false - if there's a callback already, which stays
   */
  [[nodiscard]] bool subscribe(hal::serial_receive_callback& p_callback,
                               hal::serial_event p_events);
  /// Remove the callback. If it's running, this waits until it returns.
  void unsubscribe() noexcept;

private:
  void run();
  /// Call the callback, if there is one and it asked for the event
  void report(hal::serial_event p_event);

  int m_descriptor;
  /// The thread sleeps until a file it watches has data, so only a file can
  /// wake it. To stop it, the destructor writes a byte to `m_stop_input`, which
  /// comes out of `m_stop_output`, a file that the thread watches.
  int m_stop_output = -1;
  int m_stop_input = -1;
  std::span<hal::byte> m_buffer;
  std::atomic<hal::usize> m_count = 0;
  std::atomic<std::chrono::microseconds> m_idle_time{};
  /// Held while the callback runs or changes
  std::mutex m_callback_mutex;
  hal::serial_receive_callback* m_callback = nullptr;
  hal::serial_event m_events = hal::serial_event::idle;
  std::thread m_thread;
};

/**
 * @brief A serial port on macOS, such as a USB-to-serial adapter
 *
 * Usage:
 *
 * ```cpp
 * using namespace mp_units::si::unit_symbols;
 * using namespace std::string_view_literals;
 *
 * std::array<hal::byte, 4096> receive_buffer{};
 * hal::mac::serial port(
 *   "/dev/cu.usbserial-0001", receive_buffer, { .baud_rate = 2 * MHz });
 *
 * hal::write(port, "Hello\n"sv);
 * ```
 *
 * `ls /dev/cu.*` lists the ports. Each one also has a `/dev/tty.*` name, which
 * is for answering calls from a modem: most programs that open it wait for a
 * carrier signal, which USB-to-serial adapters rarely have.
 *
 * A background thread copies received data into the receive buffer, so nothing
 * is lost while the application does something else, until the buffer wraps
 * and overwrites data that wasn't read.
 *
 * Any baud rate works, not only the standard ones, as long as the adapter
 * supports it. Check the adapter's datasheet: some adapters' drivers, such as
 * the CH343's, accept every rate, so a rate that the adapter can't make doesn't
 * always throw an exception.
 *
 * A write throws `hal::timed_out` if the port stops taking data. How long it
 * waits first depends on the baud rate, because macOS can take as long as its
 * full 16 KiB buffer needs to go out before it has space again. The limit is
 * twice that, plus 100 ms: 0.3 seconds at 2,000,000 baud, 3 seconds at 115,200
 * and 34 seconds at 9,600.
 *
 * macOS turns on a port's DTR and RTS signals when it opens the port, and this
 * driver can't prevent that. Many boards wire them to their chip's reset and
 * boot mode pins, so opening the port can leave the chip in its bootloader.
 * For a board with DTR on reset and RTS on boot mode, start its application
 * like this:
 *
 * ```cpp
 * port.rts(false);
 * port.dtr(true);
 * hal::sleep_for(100ms);
 * port.dtr(false);
 * ```
 *
 * A driver that takes a pin can use these signals too: `serial::output_pin` is
 * a `hal::output_pin` for DTR or RTS, and `serial::input_pin` is a
 * `hal::input_pin` for DSR or CTS:
 *
 * ```cpp
 * using hal::mac::serial;
 * serial::output_pin reset(port, serial::output_signal::dtr);
 * reset.level(false);
 * ```
 *
 * To run a callback when data arrives, construct a `serial::interrupt`.
 */
export class serial final : public hal::serial
{
public:
  /// The signals that this computer drives
  enum class output_signal : hal::u8
  {
    /// Data terminal ready
    dtr,
    /// Request to send
    rts
  };

  /// The signals that the device drives
  enum class input_signal : hal::u8
  {
    /// Data set ready
    dsr,
    /// Clear to send
    cts
  };

  class interrupt;
  class output_pin;
  class input_pin;

  /**
   * @brief Open a serial port
   *
   * No other program can open the port until this object is destroyed.
   *
   * @param p_path - the port's device file, such as "/dev/cu.usbserial-0001"
   * @param p_receive_buffer - where received data goes, the oldest overwritten
   * first. It must outlive the driver and hold at least one byte.
   * @param p_settings - the baud rate, stop bits and parity to start with
   * @throws hal::argument_out_of_domain - if `p_receive_buffer` is empty
   * @throws hal::no_such_device - if there's no such file, or it isn't a
   * serial port
   * @throws hal::device_or_resource_busy - if another program has the port
   * open
   * @throws hal::operation_not_permitted - if this program isn't allowed to
   * open the port
   * @throws hal::operation_not_supported - if the port refuses the settings
   * @throws hal::io_error - if the port can't be opened for another reason
   */
  explicit serial(std::string_view p_path,
                  std::span<hal::byte> p_receive_buffer
                  [[clang::lifetimebound]],
                  settings const& p_settings = {});

  serial(serial const&) = delete;
  serial& operator=(serial const&) = delete;
  serial(serial&&) = delete;
  serial& operator=(serial&&) = delete;

  /**
   * @brief Turn the DTR (data terminal ready) signal on or off
   *
   * On a USB-to-serial adapter with 3.3 V or 5 V pins, the DTR pin is low
   * while the signal is on.
   *
   * @param p_on - true turns the signal on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  void dtr(bool p_on);

  /**
   * @brief Whether the DTR (data terminal ready) signal is on
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool dtr();

  /**
   * @brief Turn the RTS (request to send) signal on or off
   *
   * On a USB-to-serial adapter with 3.3 V or 5 V pins, the RTS pin is low
   * while the signal is on.
   *
   * @param p_on - true turns the signal on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  void rts(bool p_on);

  /**
   * @brief Whether the RTS (request to send) signal is on
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool rts();

  /**
   * @brief Whether the device is turning on DSR (data set ready)
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool dsr();

  /**
   * @brief Whether the device is turning on CTS (clear to send)
   *
   * @return true - if the signal is on
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  [[nodiscard]] bool cts();

private:
  /**
   * Waits for data that's already written to go out at the old settings. A
   * pseudo-terminal has no baud rate, so it accepts them all.
   *
   * @throws hal::operation_not_supported - for `parity::forced1` and
   * `parity::forced0`, which macOS doesn't have, or a baud rate that the
   * adapter's driver refuses. The settings stay as they were.
   * @throws hal::not_connected - if the port was unplugged
   */
  void driver_configure(settings const& p_settings) override;
  /**
   * Returns once macOS has taken all of the data, which can be before it's
   * sent.
   *
   * @throws hal::timed_out - if the port takes no data for `m_write_limit`
   * @throws hal::not_connected - if the port was unplugged
   * @throws hal::io_error - if the write fails for another reason
   */
  void driver_write(mem::scatter_span<hal::byte const> p_data) override;
  hal::circular_span<hal::byte const> driver_receive_buffer() override;
  hal::usize driver_receive_count() override;

  void signal(int p_signal, bool p_on);
  bool signal(int p_signal);
  /// Throw the exception that matches errno
  [[noreturn]] void throw_errno();

  open_file m_port;
  receiver m_receiver;
  /// How long a write waits for the port to take more data. driver_configure()
  /// sets it.
  std::chrono::microseconds m_write_limit{};
};

/**
 * @brief Runs a callback when a serial port receives data
 *
 * Supports both events:
 *
 * - `idle`: nothing has arrived for as long as two bytes take at the baud rate.
 *   A USB-to-serial adapter passes data on in groups, so this can be reported
 *   in the middle of a long message.
 * - `high_water`: the receive buffer has filled to its middle or to its end.
 *
 * The callback runs on the port's own thread, at the same time as the rest of
 * the program. It isn't like an interrupt on a microcontroller, which pauses
 * the program. Share data with it through `std::atomic` or `hal::notifier`.
 *
 * Destroying the subscription waits for a callback that's running, so what the
 * callback uses can be destroyed right after.
 *
 * A port has one subscriber at a time, even with several `interrupt` objects.
 *
 * ```cpp
 * hal::mac::serial::interrupt port_interrupt(port);
 * auto const subscription = port_interrupt.on_receive(
 *   my_callback, hal::serial_event::idle | hal::serial_event::high_water);
 * ```
 */
class serial::interrupt final : public hal::serial_interrupt
{
public:
  /// @param p_port - the port whose received data to report. It must outlive
  /// this object.
  explicit interrupt(hal::ref<serial> p_port [[clang::lifetimebound]]);
  interrupt(interrupt const&) = delete;
  interrupt& operator=(interrupt const&) = delete;
  interrupt(interrupt&&) = delete;
  interrupt& operator=(interrupt&&) = delete;
  ~interrupt() = default;

private:
  void driver_on_receive(hal::serial_receive_callback& p_callback,
                         hal::serial_event p_events) override;
  void driver_clear_receive() noexcept override;

  hal::ref<serial> m_port;
};

/**
 * @brief A serial port's DTR or RTS signal, as a `hal::output_pin`
 *
 * `level(true)` drives the pin high, which turns the signal off: on adapters
 * with 3.3 V or 5 V pins, a signal's pin is low while the signal is on. An
 * adapter with RS-232 voltages, such as one with a 9-pin connector, does the
 * opposite, so its pin goes low for `level(true)`.
 *
 * Making a pin doesn't change its level. macOS turns DTR and RTS on when it
 * opens the port, so both pins start low.
 */
class serial::output_pin final : public hal::output_pin
{
public:
  /**
   * @brief Make a pin from one of a port's signals
   *
   * @param p_port - the port. It must outlive the pin.
   * @param p_signal - the signal to drive
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  output_pin(hal::ref<serial> p_port [[clang::lifetimebound]],
             output_signal p_signal);

private:
  /**
   * The pin has nothing to configure.
   *
   * @throws hal::operation_not_supported - if the settings ask for a pull
   * resistor or open drain
   */
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the port was unplugged
  bool driver_level() override;
  /// @throws hal::not_connected - if the port was unplugged
  void driver_level(bool p_high) override;

  hal::ref<serial> m_port;
  /// The signal's bit in macOS's set of signals
  int m_signal;
};

/**
 * @brief A serial port's DSR or CTS signal, as a `hal::input_pin`
 *
 * `level()` is true while the pin is high, which means that the signal is off:
 * on adapters with 3.3 V or 5 V pins, a signal's pin is low while the signal is
 * on. An adapter with RS-232 voltages, such as one with a 9-pin connector, does
 * the opposite.
 */
class serial::input_pin final : public hal::input_pin
{
public:
  /**
   * @brief Make a pin from one of a port's signals
   *
   * @param p_port - the port. It must outlive the pin.
   * @param p_signal - the signal to read
   * @throws hal::operation_not_supported - if the port has no such signal
   * @throws hal::not_connected - if the port was unplugged
   */
  input_pin(hal::ref<serial> p_port [[clang::lifetimebound]],
            input_signal p_signal);

private:
  /**
   * The pin has nothing to configure.
   *
   * @throws hal::operation_not_supported - if the settings ask for a pull
   * resistor
   */
  void driver_configure(hal::pin_settings const& p_settings) override;
  /// @throws hal::not_connected - if the port was unplugged
  bool driver_level() override;

  hal::ref<serial> m_port;
  /// The signal's bit in macOS's set of signals
  int m_signal;
};
}  // namespace hal::mac::inline v2
