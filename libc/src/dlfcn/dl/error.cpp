//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/error.h"

#include <stdarg.h>
#include "src/__support/printf_core/vasprintf_internal.h"
#include "src/__support/libc_assert.h"

namespace LIBC_NAMESPACE_DECL {
namespace dl {

// This has to be written twice as method and constructor because varargs, but
// they will probably be folded by ICF.
Error::Error(const char* format, ...) {
  va_list args;
  va_start(args, format);
  printf(format, args);
  va_end(args);
}

void Error::printf(const char* format, ...) {
  va_list args;
  va_start(args, format);
  printf(format, args);
  va_end(args);
}

void Error::printf(const char* format, va_list args) {
  // The object must be freshly default-constructed.
  LIBC_ASSERT(!_buffer);
  LIBC_ASSERT(_size == kUnused);

  // vasprintf yields a malloc'd buffer on success.
  int n = printf_core::vasprintf_compat(&_buffer, format, args);

  if (n < 0) [[unlikely]] {
    // Leave the special marker that the object is "set" but there is no string
    // allocated because it couldn't be.
    _buffer = nullptr;  // vasprintf may set it unpredictably on error.
    _size = kAllocationFailure;
    return;
  }

  LIBC_ASSERT(n > 0);
  _size = static_cast<size_t>(n);
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
