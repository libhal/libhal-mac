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

export module hal.mac:waiter;

import std;

import hal;

namespace hal::mac::inline v2 {
/**
 * @brief The waiter that `hal::sleep_for()` and drivers use on macOS
 *
 * Each thread has its own, made the first time the thread waits. Call
 * `hal::mac::install_waiter_provider()` once, before anything waits.
 *
 * A thread's waiter is destroyed when the thread ends, so nothing may still be
 * able to notify it by then.
 */
class thread_waiter final : public hal::blocking_waiter
{
public:
  /// The waiter of the thread that calls this
  static hal::blocking_waiter& current();

private:
  void driver_notify() noexcept override;
  void driver_block() override;
  hal::u64 driver_start_timeout(hal::time_duration p_timeout) override;
  bool driver_block_until(timeout& p_timeout) override;
  void driver_sleep_for(hal::time_duration p_duration) override;
  void driver_clear() noexcept override;

  std::mutex m_mutex;
  std::condition_variable m_condition;
  /// Guarded by m_mutex
  bool m_notified = false;
};

/**
 * @brief Let `hal::sleep_for()` and drivers wait on macOS
 *
 * Call it once at the start of `main()`, before anything waits and before
 * making any threads:
 *
 * ```cpp
 * int main()
 * {
 *   hal::mac::install_waiter_provider();
 *   hal::sleep_for(500ms);
 * }
 * ```
 *
 * Every thread gets a waiter of its own, so threads can wait at the same time.
 *
 * @return hal::waiter_provider - the provider that was installed before, or
 * nullptr if there was none
 */
export hal::waiter_provider install_waiter_provider() noexcept;
}  // namespace hal::mac::inline v2
