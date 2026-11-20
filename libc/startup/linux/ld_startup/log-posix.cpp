//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/ld/log-posix.h"

#include "hdr/unistd_macros.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "src/__support/CPP/string_view.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

int Log::operator()(cpp::string_view str) const {
  return static_cast<int>(posix_compat::write(STDERR_FILENO, str.data(), str.size()));
}

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL
