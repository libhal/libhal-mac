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

#include <cstdio>

#include <unistd.h>

#include <boost/ut.hpp>

import std;

import hal;
import hal.util;
import hal.mac;

namespace {
using namespace std::chrono_literals;
using namespace std::string_view_literals;

/// Connects standard input or output to a pipe, until destroyed
class redirect
{
public:
  /// @param p_descriptor - STDIN_FILENO or STDOUT_FILENO
  explicit redirect(int p_descriptor)
    : m_descriptor(p_descriptor)
    , m_original(::dup(p_descriptor))
  {
    std::array<int, 2> ends{};
    if (::pipe(ends.data()) != 0) {
      throw std::runtime_error("no pipe");
    }
    // A pipe's first end is for reading. The program gets one end, and the
    // test keeps the other.
    auto const program_end = (p_descriptor == STDIN_FILENO) ? 0U : 1U;
    ::dup2(ends[program_end], p_descriptor);
    ::close(ends[program_end]);
    m_test_end = ends[1U - program_end];
  }

  redirect(redirect const&) = delete;
  redirect& operator=(redirect const&) = delete;
  redirect(redirect&&) = delete;
  redirect& operator=(redirect&&) = delete;

  ~redirect()
  {
    ::dup2(m_original, m_descriptor);
    ::close(m_original);
    ::close(m_test_end);
  }

  [[nodiscard]] int test_end() const
  {
    return m_test_end;
  }

private:
  int m_descriptor;
  int m_original;
  int m_test_end;
};
}  // namespace

int main()
{
  using namespace boost::ut;

  "an empty receive buffer throws"_test = []() {
    // Exercise + Verify
    expect(throws<hal::argument_out_of_domain>(
      []() { hal::mac::console(std::span<hal::byte>{}); }));
  };

  "write goes to standard output, in order with print"_test = []() {
    // Setup
    std::array<char, 64> output{};
    ssize_t size = 0;
    {
      redirect const standard_output(STDOUT_FILENO);
      redirect const standard_input(STDIN_FILENO);
      std::array<hal::byte, 16> buffer{};
      hal::mac::console console(buffer);

      // Exercise
      std::print("first ");
      hal::write(console, "second"sv);
      size = ::read(standard_output.test_end(), output.data(), output.size());
    }

    // Verify
    expect(size == 12);
    expect("first second"sv == std::string_view(output.data(), 12));
  };

  "receives standard input"_test = []() {
    // Setup
    redirect const standard_input(STDIN_FILENO);
    std::array<hal::byte, 16> buffer{};
    hal::mac::console console(buffer);
    expect(that % 0 == console.receive_count());

    // Exercise
    expect(::write(standard_input.test_end(), "hello\n", 6) == 6);

    // Verify
    auto const deadline = std::chrono::steady_clock::now() + 1s;
    while ((console.receive_count() < 6) and
           (std::chrono::steady_clock::now() < deadline)) {
      std::this_thread::sleep_for(1ms);
    }
    expect(that % 6 == console.receive_count());
    expect(std::ranges::equal("hello\n"sv, std::span(buffer).first(6)));
  };

  "destroying the console doesn't wait for input"_test = []() {
    // Setup
    redirect const standard_input(STDIN_FILENO);
    std::array<hal::byte, 16> buffer{};
    std::optional<hal::mac::console> console;
    console.emplace(buffer);

    // Exercise
    auto const start = std::chrono::steady_clock::now();
    console.reset();
    auto const elapsed = std::chrono::steady_clock::now() - start;

    // Verify
    expect(elapsed < 50ms);
  };
}
