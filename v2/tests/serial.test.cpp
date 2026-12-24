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

#include <cstdlib>

#include <fcntl.h>
#include <unistd.h>

#include <boost/ut.hpp>

import std;

import hal;
import hal.mac;

namespace {
using namespace std::chrono_literals;

/**
 * @brief The device's end of a pseudo-terminal
 *
 * macOS makes a pair of connected files: this end, and one with a path that
 * opens like a serial port.
 */
class fake_device
{
public:
  fake_device()
    : m_descriptor(::posix_openpt(O_RDWR | O_NOCTTY))
  {
    if ((m_descriptor < 0) or (::grantpt(m_descriptor) != 0) or
        (::unlockpt(m_descriptor) != 0)) {
      throw std::runtime_error("no pseudo-terminal");
    }
    m_path = ::ptsname(m_descriptor);
  }

  fake_device(fake_device const&) = delete;
  fake_device& operator=(fake_device const&) = delete;
  fake_device(fake_device&&) = delete;
  fake_device& operator=(fake_device&&) = delete;

  ~fake_device()
  {
    unplug();
  }

  void unplug()
  {
    if (m_descriptor >= 0) {
      ::close(m_descriptor);
      m_descriptor = -1;
    }
  }

  [[nodiscard]] std::string const& path() const
  {
    return m_path;
  }

  void send(std::span<hal::byte const> p_data) const
  {
    while (not p_data.empty()) {
      auto const sent = ::write(m_descriptor, p_data.data(), p_data.size());
      if (sent <= 0) {
        throw std::runtime_error("can't send");
      }
      p_data = p_data.subspan(static_cast<std::size_t>(sent));
    }
  }

  /// Wait for p_count bytes from the port
  [[nodiscard]] std::vector<hal::byte> receive(std::size_t p_count) const
  {
    std::vector<hal::byte> data(p_count);
    std::span remaining(data);
    while (not remaining.empty()) {
      auto const received =
        ::read(m_descriptor, remaining.data(), remaining.size());
      if (received <= 0) {
        throw std::runtime_error("can't receive");
      }
      remaining = remaining.subspan(static_cast<std::size_t>(received));
    }
    return data;
  }

private:
  int m_descriptor;
  std::string m_path;
};

/// Wait up to a second for a port to have received p_count bytes in total
bool wait_for_count(hal::serial& p_port, hal::usize p_count)
{
  auto const deadline = std::chrono::steady_clock::now() + 1s;
  while (p_port.receive_count() < p_count) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    std::this_thread::sleep_for(1ms);
  }
  return p_port.receive_count() == p_count;
}

/// Counts the events that a port reports
struct event_counter final : hal::serial_receive_callback
{
  std::atomic<int> idle = 0;
  std::atomic<int> high_water = 0;

  void callback(hal::serial_event p_events) noexcept override
  {
    if (p_events & hal::serial_event::idle) {
      idle++;
    }
    if (p_events & hal::serial_event::high_water) {
      high_water++;
    }
  }
};

/// Wait up to a second for a counter to reach p_count
bool wait_for(std::atomic<int> const& p_counter, int p_count)
{
  auto const deadline = std::chrono::steady_clock::now() + 1s;
  while (p_counter < p_count) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

/// Every byte value, in order
std::vector<hal::byte> every_byte()
{
  std::vector<hal::byte> bytes(256);
  std::ranges::iota(bytes, hal::byte{ 0 });
  return bytes;
}
}  // namespace

int main()
{
  using namespace boost::ut;

  "a path with no port throws"_test = []() {
    // Setup
    std::array<hal::byte, 16> buffer{};

    // Exercise + Verify
    expect(throws<hal::no_such_device>(
      [&]() { hal::mac::serial("/dev/cu.not-a-port", buffer); }));
    // A file, but not a serial port
    expect(throws<hal::no_such_device>(
      [&]() { hal::mac::serial("/dev/null", buffer); }));
  };

  "an empty receive buffer throws"_test = []() {
    // Setup
    fake_device const device;

    // Exercise + Verify
    expect(throws<hal::argument_out_of_domain>(
      [&]() { hal::mac::serial(device.path(), std::span<hal::byte>{}); }));
  };

  "write sends every byte unchanged"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);
    // Includes the control characters that a terminal would act on
    auto const data = every_byte();

    // Exercise
    port.write({ data });

    // Verify
    expect(data == device.receive(data.size()));
  };

  "write sends more than macOS can buffer at once"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);
    std::vector<hal::byte> data;
    for (int i = 0; i < 100; i++) {
      data.append_range(every_byte());
    }

    // Exercise
    auto received = std::async(std::launch::async,
                               [&]() { return device.receive(data.size()); });
    port.write({ data });

    // Verify
    expect(data == received.get());
  };

  "write throws when nothing reads the data"_test = []() {
    // Setup
    using namespace mp_units::si::unit_symbols;
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer, { .baud_rate = 2 * MHz });
    // More than macOS can buffer. The device only takes data in receive(),
    // which this test never calls, so the buffer fills up and stays full.
    std::vector<hal::byte> const data(100'000);

    // Exercise
    auto const start = std::chrono::steady_clock::now();
    expect(throws<hal::timed_out>([&]() { port.write({ data }); }));
    auto const elapsed = std::chrono::steady_clock::now() - start;

    // Verify: 16 KiB takes 82 ms at this rate, so the limit is 264 ms
    expect(elapsed > 250ms);
    expect(elapsed < 600ms);
  };

  "write waits longer at a lower baud rate"_test = []() {
    // Setup
    using namespace mp_units::si::unit_symbols;
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer, { .baud_rate = 2 * MHz });
    std::vector<hal::byte> const data(100'000);

    // Exercise: 16 KiB takes 711 ms at this rate, so the limit is 1.52 s
    port.configure({ .baud_rate = 230'400 * Hz });
    auto received = std::async(std::launch::async, [&]() {
      std::this_thread::sleep_for(700ms);
      return device.receive(data.size());
    });
    expect(nothrow([&]() { port.write({ data }); }));

    // Verify
    expect(data == received.get());
  };

  "receives every byte unchanged"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 512> buffer{};
    hal::mac::serial port(device.path(), buffer);
    expect(that % 0 == port.receive_count());
    expect(that % buffer.size() == port.receive_buffer().size());
    auto const data = every_byte();

    // Exercise
    device.send(data);

    // Verify
    expect(wait_for_count(port, data.size()));
    expect(std::ranges::equal(data, std::span(buffer).first(data.size())));
  };

  "received data wraps around the buffer"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 100> buffer{};
    hal::mac::serial port(device.path(), buffer);
    auto const data = every_byte();

    // Exercise
    device.send(data);

    // Verify
    expect(wait_for_count(port, data.size()));
    auto const received = port.receive_buffer();
    // The buffer holds the last 100 bytes
    for (hal::usize i = data.size() - buffer.size(); i < data.size(); i++) {
      expect(that % data[i] == received[i]);
    }
  };

  "configure takes any baud rate, and rejects parity macOS doesn't have"_test =
    []() {
      // Setup
      using settings = hal::serial::settings;
      using namespace mp_units::si::unit_symbols;
      fake_device const device;
      std::array<hal::byte, 16> buffer{};
      hal::mac::serial port(device.path(), buffer, { .baud_rate = 2 * MHz });

      // Exercise + Verify
      expect(nothrow([&]() {
        port.configure({ .baud_rate = 12'345 * Hz,
                         .stop = settings::stop_bits::two,
                         .parity = settings::parity::even });
      }));
      expect(throws<hal::operation_not_supported>(
        [&]() { port.configure({ .parity = settings::parity::forced0 }); }));
      expect(throws<hal::operation_not_supported>(
        [&]() { port.configure({ .parity = settings::parity::forced1 }); }));
    };

  "a port without signals throws"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);

    // Exercise + Verify
    expect(throws<hal::operation_not_supported>([&]() { port.dtr(true); }));
    expect(throws<hal::operation_not_supported>([&]() { port.rts(true); }));
    expect(throws<hal::operation_not_supported>(
      [&]() { static_cast<void>(port.cts()); }));
  };

  "a callback runs after data has arrived"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 512> buffer{};
    hal::mac::serial port(device.path(), buffer);
    hal::mac::serial::interrupt interrupt(port);
    event_counter events;
    auto const subscription =
      interrupt.on_receive(events, hal::serial_event::idle);

    // Exercise + Verify
    std::array<hal::byte, 3> const data{ 'a', 'b', 'c' };
    device.send(data);
    expect(wait_for(events.idle, 1));
    expect(that % data.size() == port.receive_count());

    // Nothing more arrives, so nothing more is reported
    std::this_thread::sleep_for(20ms);
    expect(that % 1 == events.idle.load());
    expect(that % 0 == events.high_water.load());

    device.send(data);
    expect(wait_for(events.idle, 2));
  };

  "a callback runs when half of the buffer has filled"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 100> buffer{};
    hal::mac::serial port(device.path(), buffer);
    hal::mac::serial::interrupt interrupt(port);
    event_counter events;
    auto const subscription =
      interrupt.on_receive(events, hal::serial_event::high_water);
    std::array<hal::byte, 49> const almost_half{};
    std::array<hal::byte, 1> const one{};

    // Exercise + Verify
    device.send(almost_half);
    expect(wait_for_count(port, 49));
    std::this_thread::sleep_for(5ms);
    expect(that % 0 == events.high_water.load());
    device.send(one);
    expect(wait_for(events.high_water, 1));
    // The end of the buffer
    device.send(almost_half);
    device.send(one);
    expect(wait_for(events.high_water, 2));
    expect(that % 0 == events.idle.load());
  };

  "a port has one subscriber at a time"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);
    hal::mac::serial::interrupt first(port);
    hal::mac::serial::interrupt second(port);
    event_counter events;
    auto subscription = first.on_receive(events, hal::serial_event::idle);

    // Exercise + Verify
    expect(throws<hal::subscription_busy>([&]() {
      std::ignore = second.on_receive(events, hal::serial_event::idle);
    }));
    subscription.reset();
    expect(nothrow([&]() {
      std::ignore = second.on_receive(events, hal::serial_event::idle);
    }));
    std::array<hal::byte, 1> const data{ 'a' };
    device.send(data);
    expect(wait_for_count(port, 1));
    std::this_thread::sleep_for(20ms);
    expect(that % 0 == events.idle.load());
  };

  "unsubscribing waits for a callback that's running"_test = []() {
    // Setup
    struct slow_callback final : hal::serial_receive_callback
    {
      std::atomic<int> started = 0;
      std::atomic<bool> finished = false;

      void callback(hal::serial_event) noexcept override
      {
        started++;
        std::this_thread::sleep_for(50ms);
        finished = true;
      }
    };
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);
    hal::mac::serial::interrupt interrupt(port);
    slow_callback slow;
    auto subscription = interrupt.on_receive(slow, hal::serial_event::idle);
    std::array<hal::byte, 1> const data{ 'a' };
    device.send(data);
    expect(wait_for(slow.started, 1));

    // Exercise
    subscription.reset();

    // Verify
    expect(slow.finished.load());
  };

  "a pin on a port without signals throws"_test = []() {
    // Setup
    using hal::mac::serial;
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    serial port(device.path(), buffer);

    // Exercise + Verify
    expect(throws<hal::operation_not_supported>(
      [&]() { serial::output_pin(port, serial::output_signal::dtr); }));
    expect(throws<hal::operation_not_supported>(
      [&]() { serial::input_pin(port, serial::input_signal::cts); }));
  };

  "an unplugged port throws from write, and still closes"_test = []() {
    // Setup
    fake_device device;
    std::array<hal::byte, 16> buffer{};
    hal::mac::serial port(device.path(), buffer);
    std::array<hal::byte, 1> const data{ 'A' };

    // Exercise
    device.unplug();

    // Verify
    expect(throws<hal::not_connected>([&]() { port.write({ data }); }));
    expect(that % 0 == port.receive_count());
  };

  "closing a port doesn't wait for data"_test = []() {
    // Setup
    fake_device const device;
    std::array<hal::byte, 16> buffer{};
    std::optional<hal::mac::serial> port;
    port.emplace(device.path(), buffer);

    // Exercise
    auto const start = std::chrono::steady_clock::now();
    port.reset();
    auto const elapsed = std::chrono::steady_clock::now() - start;

    // Verify
    expect(elapsed < 50ms);
  };
}
