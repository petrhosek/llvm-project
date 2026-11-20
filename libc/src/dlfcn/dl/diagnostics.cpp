//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/dlfcn/dl/diagnostics.h"

#include <stdarg.h>

namespace LIBC_NAMESPACE_DECL {
namespace dl {

// This is effectively identical to Error::Printf but has to be written out
// again because varargs.  Since error_ is the first member, it should actually
// be folded with Error::Printf by ICF.
void DiagnosticsReport::printf(const char* format, ...) {
  va_list args;
  va_start(args, format);
  error.printf(format, args);
  va_end(args);
}

}  // namespace dl
} // namespace LIBC_NAMESPACE_DECL
