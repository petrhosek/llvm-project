//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Generic stack-buffered callback wrapper for printf_core.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_PRINTF_CORE_PRINTF_TO_CALLBACK_H
#define LLVM_LIBC_SRC___SUPPORT_PRINTF_CORE_PRINTF_TO_CALLBACK_H

#include "hdr/types/size_t.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/arg_list.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"
#include "src/__support/printf_core/printf_main.h"
#include "src/__support/printf_core/writer.h"

#include <stdarg.h>

namespace LIBC_NAMESPACE_DECL {
namespace printf_core {

enum class PrintfNewline : bool { NO, YES };

namespace callback_detail {

struct CallbackWriteHook {
  int (*write)(cpp::string_view str, void *hook);
  void *hook;
};

LIBC_INLINE int callback_write_hook_sink(cpp::string_view str, void *arg) {
  const auto *wh = static_cast<const CallbackWriteHook *>(arg);
  return wh->write(str, wh->hook);
}

LIBC_INLINE constexpr cpp::string_view maybe_newline(PrintfNewline newline) {
  if (newline == PrintfNewline::YES)
    return "\n";
  return {};
}

} // namespace callback_detail

LIBC_INLINE int printf_to_callback_impl(int (*write)(cpp::string_view str,
                                                     void *hook),
                                        void *hook, cpp::span<char> buffer,
                                        PrintfNewline newline,
                                        const char *format, va_list args) {
  callback_detail::CallbackWriteHook write_hook = {write, hook};
  Writer writer = make_writer(
      buffer.data(), buffer.size(),
      &overflow_write_flush_to_sink<char,
                                    callback_detail::callback_write_hook_sink>,
      &write_hook);

  ::LIBC_NAMESPACE::internal::ArgList arg_list(args);
  auto wrote = printf_main(&writer, format, arg_list);
  if (LIBC_UNLIKELY(!wrote.has_value()))
    return -1;

  int n =
      overflow_write_flush_to_sink<char,
                                   callback_detail::callback_write_hook_sink>(
          writer.get_write_buffer(), callback_detail::maybe_newline(newline),
          &write_hook);
  if (LIBC_UNLIKELY(n < 0))
    return -1;

  return static_cast<int>(wrote.value()) +
         (newline == PrintfNewline::YES ? 1 : 0);
}

template <size_t BufferSize, PrintfNewline AddNewline = PrintfNewline::NO,
          typename T>
LIBC_INLINE int printf_to_callback(T &&write, const char *format,
                                   va_list args) {
  static_assert(cpp::is_invocable_r_v<int, T &, cpp::string_view>);
  cpp::function_ref<int(cpp::string_view)> fn(write);
  auto thunk = +[](cpp::string_view str, void *hook) -> int {
    return (*static_cast<cpp::function_ref<int(cpp::string_view)> *>(hook))(
        str);
  };
  char buffer[BufferSize];
  return printf_to_callback_impl(thunk, &fn,
                                 cpp::span<char>(buffer, BufferSize),
                                 AddNewline, format, args);
}

template <size_t BufferSize, PrintfNewline AddNewline = PrintfNewline::NO,
          typename T>
[[gnu::format(printf, 2, 3)]] LIBC_INLINE int
printf_to_callback(T &&write, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int result = printf_to_callback<BufferSize, AddNewline>(
      cpp::forward<T>(write), format, args);
  va_end(args);
  return result;
}

template <size_t BufferSize, PrintfNewline AddNewline = PrintfNewline::NO,
          typename T>
LIBC_INLINE constexpr auto make_printf_to_callback(T write) {
  return [write = cpp::move(write)](const char *format, auto... args) mutable {
    return printf_to_callback<BufferSize, AddNewline>(write, format, args...);
  };
}

} // namespace printf_core
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_PRINTF_CORE_PRINTF_TO_CALLBACK_H
