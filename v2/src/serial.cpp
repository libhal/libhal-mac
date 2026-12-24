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

#include <cerrno>

// For IOSSIOSPEED, Apple's own request for setting a baud rate. The standard
// way, in <termios.h>, only takes a fixed list of rates that ends at 230,400.
#include <IOKit/serial/ioss.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

module hal.mac;

import std;

import hal;

import :serial;

namespace hal::mac::inline v2 {
open_file::open_file(int p_descriptor)
  : m_descriptor(p_descriptor)
{
}

open_file::~open_file()
{
  ::close(m_descriptor);
}

int open_file::descriptor() const
{
  return m_descriptor;
}

receiver::receiver(int p_descriptor, std::span<hal::byte> p_buffer)
  : m_descriptor(p_descriptor)
  , m_buffer(p_buffer)
{
  // A pipe is two connected files: bytes written to the second come out of the
  // first. The destructor uses it to wake the thread and stop it.
  std::array<int, 2> ends{};
  if (::pipe(ends.data()) != 0) {
    throw hal::io_error(this);
  }
  m_stop_output = ends[0];
  m_stop_input = ends[1];
}

receiver::~receiver()
{
  if (m_thread.joinable()) {
    char const anything = 0;
    // This can't fail: the pipe is empty, and both of its ends are open
    std::ignore = ::write(m_stop_input, &anything, sizeof(anything));
    m_thread.join();
  }
  ::close(m_stop_output);
  ::close(m_stop_input);
}

void receiver::start()
{
  m_thread = std::thread(&receiver::run, this);
}

hal::circular_span<hal::byte const> receiver::buffer() const
{
  return m_buffer;
}

hal::usize receiver::count() const
{
  // Acquire pairs with the release in run(), so that the bytes this count
  // covers are visible to the caller
  return m_count.load(std::memory_order_acquire);
}

void receiver::idle_time(std::chrono::microseconds p_time)
{
  m_idle_time = p_time;
}

bool receiver::subscribe(hal::serial_receive_callback& p_callback,
                         hal::serial_event p_events)
{
  std::scoped_lock const hold(m_callback_mutex);
  if (m_callback != nullptr) {
    return false;
  }
  m_callback = &p_callback;
  m_events = p_events;
  return true;
}

void receiver::unsubscribe() noexcept
{
  std::scoped_lock const hold(m_callback_mutex);
  m_callback = nullptr;
}

void receiver::report(hal::serial_event p_event)
{
  std::scoped_lock const hold(m_callback_mutex);
  if ((m_callback != nullptr) and (m_events & p_event)) {
    m_callback->callback(p_event);
  }
}

void receiver::run()
{
  // How many times a buffer has filled to its middle or its end, after this
  // many bytes
  auto const halves_filled = [this](hal::usize p_count) {
    auto const laps = p_count / m_buffer.size();
    auto const position = p_count % m_buffer.size();
    return (2 * laps) + (position >= (m_buffer.size() / 2) ? 1 : 0);
  };
  // Whether data has arrived that `idle` wasn't reported for
  bool receiving = false;

  while (true) {
    // Sleep until the port has data or the destructor writes to the pipe.
    //
    // An fd_set is a set of open files. FD_ZERO empties it and FD_SET adds a
    // file. select() sleeps until a file in the set has data to read, then
    // removes the files that don't, so FD_ISSET tells which one woke it. That
    // changes the set, so it's made again for each wait.
    //
    // poll() does the same with less setup, but not for devices on macOS.
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(m_descriptor, &readable);
    FD_SET(m_stop_output, &readable);
    // The first parameter is one more than the highest descriptor in the set.
    // The next two are files to wait on for writing and for errors, which
    // aren't needed here. The last is a time limit, or null to wait forever.
    // Only a port that was receiving can become idle.
    timeval idle_time{
      .tv_sec = 0,
      .tv_usec = static_cast<suseconds_t>(m_idle_time.load().count()),
    };
    auto const ready = ::select(std::max(m_descriptor, m_stop_output) + 1,
                                &readable,
                                nullptr,
                                nullptr,
                                receiving ? &idle_time : nullptr);
    if (ready == 0) {
      receiving = false;
      report(hal::serial_event::idle);
      continue;
    }
    if (ready < 0) {
      // EINTR: a signal for this program ended the wait early
      if (errno == EINTR) {
        continue;
      }
      return;
    }
    if (FD_ISSET(m_stop_output, &readable)) {
      return;
    }

    // Read straight into the buffer, up to its end
    auto const count = m_count.load(std::memory_order_relaxed);
    auto const space = m_buffer.subspan(count % m_buffer.size());
    auto const received = ::read(m_descriptor, space.data(), space.size());
    if (received > 0) {
      auto const new_count = count + static_cast<hal::usize>(received);
      m_count.store(new_count, std::memory_order_release);
      receiving = true;
      if (halves_filled(new_count) != halves_filled(count)) {
        report(hal::serial_event::high_water);
      }
    } else if ((received == 0) or ((errno != EAGAIN) and (errno != EINTR))) {
      // No more data will come
      return;
    }
  }
}

namespace {
/// Open a port for a serial object, or throw if that isn't possible
int open_port(std::string_view p_path, void const* p_instance)
{
  // open() needs a null character after the path, which a string_view may not
  // have, so this makes a copy that has one.
  //
  // The copy is an exception to libhal's rule on memory. Normally, memory is
  // only allocated during startup and never freed, but this is freed when the
  // function returns. That's fine on a computer, which has plenty of memory.
  std::string const path(p_path);
  // - O_NOCTTY: don't let the port become this program's terminal, whose
  //   control characters could stop the program.
  // - O_NONBLOCK: don't wait for the device to turn on its carrier detect
  //   signal. It also keeps read() and write() from waiting, which select()
  //   does instead, with a time limit.
  auto const descriptor =
    ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
  if (descriptor < 0) {
    switch (errno) {
      case ENOENT:
      case ENXIO:
      case ENODEV:
      case EISDIR:
        throw hal::no_such_device(0, p_instance);
      case EBUSY:
        throw hal::device_or_resource_busy(p_instance);
      case EACCES:
      case EPERM:
        throw hal::operation_not_permitted(p_instance);
      default:
        throw hal::io_error(p_instance);
    }
  }
  return descriptor;
}
}  // namespace

serial::serial(std::string_view p_path,
               std::span<hal::byte> p_receive_buffer,
               settings const& p_settings)
  : m_port(open_port(p_path, this))
  , m_receiver(m_port.descriptor(), p_receive_buffer)
{
  if (p_receive_buffer.empty()) {
    throw hal::argument_out_of_domain(this);
  }
  if (::isatty(m_port.descriptor()) == 0) {
    throw hal::no_such_device(0, this);
  }
  // Refuse to share the port. Two programs that read from one port each get
  // part of the data.
  if (::ioctl(m_port.descriptor(), TIOCEXCL) != 0) {
    throw_errno();
  }

  driver_configure(p_settings);

  // Last, so that nothing is received at the wrong settings
  m_receiver.start();
}

void serial::throw_errno()
{
  switch (errno) {
    // What macOS reports for an unplugged adapter
    case ENXIO:
    case EIO:
      throw hal::not_connected(this);
    case ENOTTY:
    case EINVAL:
      throw hal::operation_not_supported(this);
    default:
      throw hal::io_error(this);
  }
}

void serial::driver_configure(settings const& p_settings)
{
  termios format{};
  if (::tcgetattr(m_port.descriptor(), &format) != 0) {
    throw_errno();
  }

  // Pass every byte through unchanged: no line editing, echo or flow control
  ::cfmakeraw(&format);
  // Receive data, and ignore the carrier detect signal
  format.c_cflag |= CREAD | CLOCAL;

  switch (p_settings.stop) {
    case settings::stop_bits::one:
      format.c_cflag &= ~static_cast<tcflag_t>(CSTOPB);
      break;
    case settings::stop_bits::two:
      format.c_cflag |= CSTOPB;
      break;
  }

  format.c_cflag &= ~static_cast<tcflag_t>(PARENB | PARODD);
  switch (p_settings.parity) {
    case settings::parity::none:
      break;
    case settings::parity::even:
      format.c_cflag |= PARENB;
      break;
    case settings::parity::odd:
      format.c_cflag |= PARENB | PARODD;
      break;
    case settings::parity::forced1:
    case settings::parity::forced0:
      throw hal::operation_not_supported(this);
  }

  // Let data that's already written go out at the old settings
  if (::tcdrain(m_port.descriptor()) != 0) {
    throw_errno();
  }

  // tcsetattr() sets the format, but also a baud rate, and only takes standard
  // ones. IOSSIOSPEED takes any rate, but the next tcsetattr() undoes it. So
  // set the rate first, which changes nothing if the adapter's driver refuses
  // it, and again after the format is set.
  auto const set_baud_rate = [this, &p_settings]() {
    auto baud_rate = static_cast<speed_t>(
      p_settings.baud_rate.numerical_value_in(mp_units::si::hertz));
    auto const result = ::ioctl(m_port.descriptor(), IOSSIOSPEED, &baud_rate);
    // ENOTTY: a pseudo-terminal, which has no baud rate
    if ((result != 0) and (errno != ENOTTY)) {
      throw_errno();
    }
  };
  set_baud_rate();
  // Any standard rate works here. The one from tcgetattr() isn't always
  // standard: it's the rate that the last IOSSIOSPEED set.
  ::cfsetspeed(&format, B9600);
  if (::tcsetattr(m_port.descriptor(), TCSANOW, &format) != 0) {
    throw_errno();
  }
  set_baud_rate();

  // Measured: once macOS's buffer is full, it takes no more data until nearly
  // all of it has gone out. Doubling that time covers slower adapters, and the
  // extra bits per byte with parity or two stop bits.
  constexpr hal::i64 buffer_bytes = 16'384;
  constexpr hal::i64 bits_per_byte = 10;
  constexpr hal::i64 buffer_bits = buffer_bytes * bits_per_byte;
  constexpr hal::i64 microseconds_per_second = 1'000'000;

  hal::i64 const requested_rate =
    p_settings.baud_rate.numerical_value_in(mp_units::si::hertz);
  // At least 1, to never divide by 0
  auto const baud_rate = std::max(requested_rate, hal::i64{ 1 });

  using namespace std::chrono_literals;
  auto const buffer_time = std::chrono::microseconds(
    (buffer_bits * microseconds_per_second) / baud_rate);
  m_write_limit = (2 * buffer_time) + 100ms;

  // At most half a second, because select() takes less than a second in
  // microseconds
  constexpr hal::i64 two_bytes_bits = 2 * bits_per_byte;
  auto const two_bytes_time = std::chrono::microseconds(
    (two_bytes_bits * microseconds_per_second) / baud_rate);
  m_receiver.idle_time(
    std::min<std::chrono::microseconds>(two_bytes_time, 500ms));
}

void serial::driver_write(mem::scatter_span<hal::byte const> p_data)
{
  auto const port = m_port.descriptor();
  for (auto remaining : p_data.spans()) {
    while (not remaining.empty()) {
      auto const written = ::write(port, remaining.data(), remaining.size());
      if (written > 0) {
        remaining = remaining.subspan(static_cast<hal::usize>(written));
        continue;
      }
      if ((written < 0) and (errno != EAGAIN) and (errno != EINTR)) {
        throw_errno();
      }

      // macOS's own buffer is full, so wait for space in it. This is the same
      // wait as in receiver::run(), but for a file that's ready to be written,
      // and with a time limit. select() returns 0 when the time is up.
      fd_set writable;
      FD_ZERO(&writable);
      FD_SET(port, &writable);
      auto const seconds =
        std::chrono::floor<std::chrono::seconds>(m_write_limit);
      timeval time_limit{
        .tv_sec = static_cast<time_t>(seconds.count()),
        .tv_usec = static_cast<suseconds_t>((m_write_limit - seconds).count()),
      };
      if (::select(port + 1, nullptr, &writable, nullptr, &time_limit) == 0) {
        throw hal::timed_out(this);
      }
    }
  }
}

hal::circular_span<hal::byte const> serial::driver_receive_buffer()
{
  return m_receiver.buffer();
}

hal::usize serial::driver_receive_count()
{
  return m_receiver.count();
}

void serial::signal(int p_signal, bool p_on)
{
  // TIOCMBIS turns signals on, and TIOCMBIC turns them off
  if (::ioctl(m_port.descriptor(), p_on ? TIOCMBIS : TIOCMBIC, &p_signal) !=
      0) {
    throw_errno();
  }
}

bool serial::signal(int p_signal)
{
  // TIOCMGET gets the state of every signal, one bit each
  int signals = 0;
  if (::ioctl(m_port.descriptor(), TIOCMGET, &signals) != 0) {
    throw_errno();
  }
  return (static_cast<unsigned>(signals) & static_cast<unsigned>(p_signal)) !=
         0U;
}

void serial::dtr(bool p_on)
{
  signal(TIOCM_DTR, p_on);
}

bool serial::dtr()
{
  return signal(TIOCM_DTR);
}

void serial::rts(bool p_on)
{
  signal(TIOCM_RTS, p_on);
}

bool serial::rts()
{
  return signal(TIOCM_RTS);
}

bool serial::dsr()
{
  return signal(TIOCM_DSR);
}

bool serial::cts()
{
  return signal(TIOCM_CTS);
}

serial::interrupt::interrupt(hal::ref<serial> p_port)
  : m_port(p_port)
{
}

void serial::interrupt::driver_on_receive(
  hal::serial_receive_callback& p_callback,
  hal::serial_event p_events)
{
  constexpr auto supported =
    hal::serial_event::idle | hal::serial_event::high_water;
  if ((p_events | supported) != supported) {
    throw hal::operation_not_supported(this);
  }
  if (not m_port->m_receiver.subscribe(p_callback, p_events)) {
    throw hal::subscription_busy(this);
  }
}

void serial::interrupt::driver_clear_receive() noexcept
{
  m_port->m_receiver.unsubscribe();
}

serial::output_pin::output_pin(hal::ref<serial> p_port, output_signal p_signal)
  : m_port(p_port)
  , m_signal(p_signal == output_signal::dtr ? TIOCM_DTR : TIOCM_RTS)
{
  // Throws if the port doesn't have the signal
  std::ignore = m_port->signal(m_signal);
}

void serial::output_pin::driver_configure(hal::pin_settings const& p_settings)
{
  if ((p_settings.resistor != hal::pin_resistor::none) or
      p_settings.open_drain) {
    throw hal::operation_not_supported(this);
  }
}

bool serial::output_pin::driver_level()
{
  return not m_port->signal(m_signal);
}

void serial::output_pin::driver_level(bool p_high)
{
  m_port->signal(m_signal, not p_high);
}

serial::input_pin::input_pin(hal::ref<serial> p_port, input_signal p_signal)
  : m_port(p_port)
  , m_signal(p_signal == input_signal::dsr ? TIOCM_DSR : TIOCM_CTS)
{
  // Throws if the port doesn't have the signal
  std::ignore = m_port->signal(m_signal);
}

void serial::input_pin::driver_configure(hal::pin_settings const& p_settings)
{
  if (p_settings.resistor != hal::pin_resistor::none) {
    throw hal::operation_not_supported(this);
  }
}

bool serial::input_pin::driver_level()
{
  return not m_port->signal(m_signal);
}
}  // namespace hal::mac::inline v2
