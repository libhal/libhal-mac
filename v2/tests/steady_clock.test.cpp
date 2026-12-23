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

  "the clock counts nanoseconds from when it was made"_test = []() {
    // Setup
    auto const before = std::chrono::steady_clock::now();
    hal::mac::steady_clock clock;

    // Exercise
    auto const first = clock.uptime();
    std::this_thread::sleep_for(20ms);
    auto const second = clock.uptime();

    // Verify
    std::chrono::nanoseconds const elapsed =
      std::chrono::steady_clock::now() - before;
    expect(second - first >= 20'000'000U);
    expect(std::cmp_less_equal(second, elapsed.count()));
    expect(clock.frequency() == 1'000'000'000U * mp_units::si::hertz);
  };

  "a busy wait on the clock lasts long enough"_test = []() {
    // Setup
    hal::mac::steady_clock clock;
    auto const start = std::chrono::steady_clock::now();

    // Exercise
    hal::busy_wait_without_yielding_for(clock, 500us);

    // Verify
    expect(std::chrono::steady_clock::now() - start >= 500us);
  };
}
