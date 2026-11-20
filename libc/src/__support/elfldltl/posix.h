//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_POSIX_H
#define LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_POSIX_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/OSUtil/posix_syscalls.h"

#include "src/__support/CPP/string_view.h"

#include "src/__support/elfldltl/internal/diagnostics-printf.h"

namespace LIBC_NAMESPACE_DECL {
namespace elfldltl {

// PosixError is used to describe an errno value for diagnostics, see the
// diagnostics.h API describing SystemError where this type is most often
// useful.
struct PosixError {
  LIBC_INLINE constexpr int operator*() const { return errnum; }

  LIBC_INLINE constexpr bool operator==(PosixError other) const { return errnum == other.errnum; }
  LIBC_INLINE constexpr bool operator!=(PosixError other) const { return !(*this == other); }

  LIBC_INLINE const char* c_str() const { return posix_compat::strerror(errnum); }
  LIBC_INLINE cpp::string_view str() const { return c_str(); }

  int errnum;
};

// This allows PosixError to be correctly printed by PrintfDiagnosticsReport.
// See internal/diagnostics-printf.h
template <>
struct internal::PrintfType<PosixError> : public internal::PrintfType<const char*> {
  LIBC_INLINE static auto arguments(PosixError err) {
    return internal::PrintfType<const char*>::arguments(err.c_str());
  }
};

}  // namespace elfldltl
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ELFLDLTL_POSIX_H
