//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_LD_LOG_POSIX_H
#define LLVM_LIBC_SRC___SUPPORT_LD_LOG_POSIX_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/string_view.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// This is a callable object that gets output to stderr.
// It should be called with a single full log message ending in a newline.
class Log {
 public:
  // This is a recommended maximum buffer size to use for log messages.
  // A message longer than this can be split across multiple lines.
  static LIBC_INLINE_VAR constexpr size_t BUFFER_SIZE = 128;

  // Returns the number of chars written, or -1.
  int operator()(cpp::string_view str) const;

  // Returns true if there is any point in calling the output function.
  // Formatting output can be skipped if it won't go anywhere, but that's
  // presumed never to be the case for the POSIX stderr version.
  LIBC_INLINE constexpr explicit operator bool() const { return true; }
};

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_LD_LOG_POSIX_H
