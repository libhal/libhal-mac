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

module hal.mac;

import std;

import hal;

import :steady_clock;

namespace hal::mac::inline v2 {
hal::hertz steady_clock::driver_frequency()
{
  return 1'000'000'000 * mp_units::si::hertz;
}

hal::u64 steady_clock::driver_uptime()
{
  std::chrono::nanoseconds const uptime =
    std::chrono::steady_clock::now() - m_start;
  return static_cast<hal::u64>(uptime.count());
}
}  // namespace hal::mac::inline v2
