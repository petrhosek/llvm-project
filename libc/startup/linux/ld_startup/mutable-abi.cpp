//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "startup/linux/ld_startup/mutable-abi.h"

#include "src/__support/macros/attributes.h"

// This just defines the exported ABI symbols, which should go into .bss and be
// initialized at runtime.  These are in their own translation unit because the
// stub ld.so for out-of-process dynamic linking needs only this.

namespace LIBC_NAMESPACE_DECL {
[[gnu::visibility("protected")]] LIBC_CONSTINIT ld::abi::Abi<> ld::mutable_abi;

[[gnu::visibility("protected")]] LIBC_CONSTINIT ld::abi::Abi<>::RDebug ld::mutable_r_debug;
} // namespace LIBC_NAMESPACE_DECL
