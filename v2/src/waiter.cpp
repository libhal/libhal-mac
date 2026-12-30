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

import :waiter;

namespace hal::mac::inline v2 {
namespace {
/// The clock behind `now()`, shared by the waiters of every thread
using wait_clock = std::chrono::steady_clock;
static_assert(std::same_as<wait_clock::duration, hal::time_duration>);
}  // namespace

hal::blocking_waiter& thread_waiter::current()
{
  thread_local thread_waiter waiter;
  return waiter;
}

void thread_waiter::driver_notify() noexcept
{
  {
    std::scoped_lock const hold(m_mutex);
    m_notified = true;
  }
  m_condition.notify_one();
}

void thread_waiter::driver_block()
{
  std::unique_lock hold(m_mutex);
  m_condition.wait(hold, [this]() { return m_notified; });
  m_notified = false;
}

hal::blocking_waiter::time_point thread_waiter::driver_now()
{
  return time_point(wait_clock::now().time_since_epoch());
}

bool thread_waiter::driver_block_until(time_point p_deadline)
{
  wait_clock::time_point const deadline(p_deadline.time_since_epoch());

  std::unique_lock hold(m_mutex);
  m_condition.wait_until(hold, deadline, [this]() { return m_notified; });
  return std::exchange(m_notified, false);
}

void thread_waiter::driver_sleep_for(hal::time_duration p_duration)
{
  std::this_thread::sleep_for(p_duration);
}

void thread_waiter::driver_clear() noexcept
{
  std::scoped_lock const hold(m_mutex);
  m_notified = false;
}

hal::waiter_provider install_waiter_provider() noexcept
{
  return hal::set_waiter_provider(&thread_waiter::current);
}
}  // namespace hal::mac::inline v2
