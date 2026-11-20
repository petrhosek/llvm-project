//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "src/__support/macros/config.h"
#include "src/__support/libc_assert.h"


// TODO(https://fxbug.dev/326312148): These should print something useful
// instead of just crashing.

namespace LIBC_NAMESPACE_DECL {
extern "C" void __assert_fail(const char*, const char*, int, const char*) { __builtin_trap(); }

extern "C" void __zx_panic(const char* format, ...) { __builtin_trap(); }
} // namespace LIBC_NAMESPACE_DECL


// GCC has an implicit declaration of abort with default visibility even under
// -fvisibility=hidden.  Even with an explicit attribute on the definition, it
// will just ignore it (with a warning) because of the "previous" declaration.
// So instead of `extern "C"`, declare a different function from the language
// perspective (one that would get a mangled name) but override its linkage
// name explicitly.
namespace LIBC_NAMESPACE_DECL {
void abort() __asm__("abort");
void abort() { __builtin_trap(); }
} // namespace LIBC_NAMESPACE_DECL
