//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Unittests for printf_to_callback and vasprintf_compat.
///
//===----------------------------------------------------------------------===//

#include "hdr/func/free.h"
#include "src/__support/CPP/string.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/printf_core/printf_to_callback.h"
#include "src/__support/printf_core/vasprintf_internal.h"
#include "test/UnitTest/Test.h"

#include <stdarg.h>

using LIBC_NAMESPACE::cpp::string;
using LIBC_NAMESPACE::cpp::string_view;
using LIBC_NAMESPACE::printf_core::make_printf_to_callback;
using LIBC_NAMESPACE::printf_core::printf_to_callback;
using LIBC_NAMESPACE::printf_core::PrintfNewline;
using LIBC_NAMESPACE::printf_core::vasprintf_compat;

namespace {

[[gnu::format(printf, 2, 3)]] int call_vasprintf_compat(char **out,
                                                        const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int res = vasprintf_compat(out, fmt, ap);
  va_end(ap);
  return res;
}

} // namespace

TEST(LlvmLibcPrintfToCallbackTest, MultiFlushNewlineAndErrorPropagation) {
  string out;
  int chunks = 0;
  auto sink = [&](string_view sv) -> int {
    out += sv;
    ++chunks;
    return 0;
  };

  int written = printf_to_callback<8, PrintfNewline::NO>(
      sink, "elf-%s-%d-%x", "dynamic", 42, 0xbeefU);
  EXPECT_EQ(written, static_cast<int>(out.size()));
  EXPECT_EQ(string_view(out), string_view("elf-dynamic-42-beef"));
  EXPECT_GE(chunks, 2);

  out.clear();
  auto printer = make_printf_to_callback<16, PrintfNewline::YES>(
      [&out](string_view sv) -> int {
        out += sv;
        return 0;
      });
  int written_nl = printer("hello %d", 7);
  EXPECT_EQ(written_nl, 8);
  EXPECT_EQ(string_view(out), string_view("hello 7\n"));

  int err = printf_to_callback<8, PrintfNewline::NO>(
      [](string_view) -> int { return -1; }, "0123456789abcdef");
  EXPECT_EQ(err, -1);
}

TEST(LlvmLibcPrintfToCallbackTest, VasprintfCompatSmallAndLargeBuffers) {
  char *small_buf = nullptr;
  int small_len = call_vasprintf_compat(&small_buf, "sym:%s:%d", "main", 99);
  ASSERT_EQ(small_len, 11);
  ASSERT_NE(small_buf, nullptr);
  EXPECT_STREQ(small_buf, "sym:main:99");
  ::free(small_buf);

  // Exceed DEFAULT_BUFFER_SIZE (200 bytes) to exercise heap buffer growth.
  char *large_buf = nullptr;
  int large_len = call_vasprintf_compat(&large_buf, "%0240d-%s", 7, "end");
  ASSERT_EQ(large_len, 244);
  ASSERT_NE(large_buf, nullptr);
  EXPECT_EQ(large_buf[239], '7');
  EXPECT_STREQ(large_buf + 240, "-end");
  ::free(large_buf);
}
