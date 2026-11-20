//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "startup/linux/ld_startup/startup-diagnostics.h"

#include <stdarg.h>

#include "src/__support/printf_core/printf_to_callback.h"

#include "startup/linux/ld_startup/posix.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

void DiagnosticsReport::printf(const char* format, ...) const {
  va_list args;
  va_start(args, format);
  printf(format, args);
  va_end(args);
}

// The formatted message from elfldltl::PrintfDiagnosticsReport should be a
// single line with no newline, so append one.
void DiagnosticsReport::printf(const char* format, va_list args) const {
  using LIBC_NAMESPACE::printf_core::printf_to_callback;
  using LIBC_NAMESPACE::printf_core::PrintfNewline;
  printf_to_callback<Log::BUFFER_SIZE, PrintfNewline::YES>(_startup.log, format, args);
}

template <>
void DiagnosticsReport::report_module_loaded<StartupModule>(const StartupModule& module) const {
  if (_startup.ld_debug) {
    module_symbolizer_context<Log::BUFFER_SIZE>(_startup.log, module);
  }
}

void check_errors(Diagnostics& diag) {
  if (diag.errors() == 0) [[likely]] {
    return;
  }

  diag.report()("startup dynamic linking failed with", diag.errors(), " errors and",
                diag.warnings(), " warnings");
  __builtin_trap();
}

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL
