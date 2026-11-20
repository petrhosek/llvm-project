//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_MUTABLE_ABI_H
#define LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_MUTABLE_ABI_H

#include "src/__support/macros/config.h"
#include "src/__support/ld/abi.h"
#include "src/__support/ld/tls.h"

namespace LIBC_NAMESPACE_DECL {
namespace ld {

// This is the mutable view of the exported ld::abi::_ld_abi symbol.
// In the startup dynamic linker, it's actually mutable data.
[[gnu::visibility("protected")]] extern abi::Abi<> mutable_abi __asm__("_ld_abi");

// This is not part of the passive ABI proper but is an exported symbol for
// the benefit of debuggers that look for it traditionally.
[[gnu::visibility("protected")]] extern abi::Abi<>::RDebug mutable_r_debug __asm__("_r_debug");

}  // namespace ld
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_STARTUP_LINUX_LD_STARTUP_MUTABLE_ABI_H
