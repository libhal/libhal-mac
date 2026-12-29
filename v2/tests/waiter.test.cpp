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

#include <boost/ut.hpp>

import std;

import hal;
import hal.mac;

int main()
{
  using namespace boost::ut;
  using namespace std::chrono_literals;
  using std_clock = std::chrono::steady_clock;

  expect(hal::mac::install_waiter_provider() == nullptr);

  "sleep_for never ends early, even when notified"_test = []() {
    // Setup
    auto const start = std_clock::now();

    // Exercise
    hal::current_waiter().notify();
    hal::sleep_for(20ms);

    // Verify
    expect(std_clock::now() - start >= 20ms);
    hal::current_waiter().clear();
  };

  "a notification before block is kept"_test = []() {
    // Setup
    // block() has no time limit, so it gets a thread of its own. If the
    // notification is lost, this test fails after a second rather than never
    // ending.
    std::promise<hal::blocking_waiter*> waiting;
    std::promise<bool> notified_again;
    auto second_wait = notified_again.get_future();
    std::jthread const other([&waiting, &notified_again]() {
      auto& waiter = hal::current_waiter();
      waiter.notify();
      waiting.set_value(&waiter);

      // Exercise
      waiter.block();
      notified_again.set_value(waiter.block_for(1ms));
    });
    auto* const waiter = waiting.get_future().get();

    // Verify
    auto const returned = second_wait.wait_for(1s) == std::future_status::ready;
    expect(returned);
    if (not returned) {
      // Let the thread end
      waiter->notify();
    }
    // The first block used the notification up
    expect(not second_wait.get());
  };

  "clear discards a notification"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();
    waiter.notify();

    // Exercise
    waiter.clear();

    // Verify
    expect(not waiter.block_for(1ms));
  };

  "block_for waits for the whole timeout"_test = []() {
    // Setup
    auto const start = std_clock::now();

    // Exercise
    auto const notified = hal::current_waiter().block_for(20ms);

    // Verify
    expect(not notified);
    expect(std_clock::now() - start >= 20ms);
  };

  "another thread's notification ends the longest possible wait"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();
    std::jthread const other([&waiter]() {
      std::this_thread::sleep_for(20ms);
      waiter.notify();
    });

    // Exercise + Verify
    expect(waiter.block_for(hal::time_duration::max()));
  };

  "a zero or negative timeout only checks for a notification"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();

    // Exercise + Verify
    expect(not waiter.block_for(0ms));
    expect(not waiter.block_for(-1ms));
    waiter.notify();
    expect(waiter.block_for(0ms));
  };

  "notifications don't extend a timeout"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();
    std::atomic<bool> stop = false;
    std::jthread const other([&waiter, &stop]() {
      while (not stop) {
        waiter.notify();
        std::this_thread::sleep_for(1ms);
      }
    });
    auto const start = std_clock::now();
    auto limit = waiter.start_timeout(20ms);

    // Exercise
    while (waiter.block_until(limit) and std_clock::now() - start < 1s) {
      continue;
    }
    auto const waited = std_clock::now() - start;
    stop = true;

    // Verify
    expect(waited >= 20ms);
    expect(waited < 1s);
  };

  "a timeout accepts one notification after its time ran out"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();
    waiter.clear();
    auto limit = waiter.start_timeout(0ms);

    // Exercise
    waiter.notify();
    auto const first = waiter.block_until(limit);
    waiter.notify();
    auto const second = waiter.block_until(limit);

    // Verify
    expect(first);
    expect(not second);
  };

  "waiting for something else counts toward a timeout"_test = []() {
    // Setup
    auto& waiter = hal::current_waiter();
    waiter.clear();
    auto limit = waiter.start_timeout(20ms);

    // Exercise
    hal::sleep_for(30ms);
    auto const start = std_clock::now();
    auto const notified = waiter.block_until(limit);
    auto const waited = std_clock::now() - start;

    // Verify
    expect(not notified);
    expect(waited < 15ms);
  };

  "each thread has its own waiter"_test = []() {
    // Setup
    auto const* const mine = &hal::current_waiter();
    hal::blocking_waiter const* other = nullptr;

    // Exercise
    std::jthread([&other]() { other = &hal::current_waiter(); }).join();

    // Verify
    expect(mine == &hal::current_waiter());
    expect(other != nullptr);
    expect(other != mine);
  };
}
