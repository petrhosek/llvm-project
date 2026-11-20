//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Standalone errno and freestanding memory intrinsics for libc-ld.so startup.
///
//===----------------------------------------------------------------------===//

#include "hdr/types/size_t.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/string/memory_utils/inline_memcmp.h"
#include "src/string/memory_utils/inline_memcpy.h"
#include "src/string/memory_utils/inline_memmove.h"
#include "src/string/memory_utils/inline_memset.h"

namespace LIBC_NAMESPACE_DECL {

// Standalone dynamic linker runs at _start before any thread pointer (%fs /
// tpidr_el0 / tp) exists, so provide single-threaded static errno storage
// instead of linking TLS-backed libc.src.errno.errno.
// NOLINTBEGIN(readability-identifier-naming)
extern "C" [[gnu::visibility("hidden")]] int *__llvm_libc_errno() noexcept {
  static int startup_errno = 0;
  return &startup_errno;
}
// NOLINTEND(readability-identifier-naming)

// Hidden freestanding definitions required by the C++ ABI for aggregate
// initialization and struct copies when linking with -nostdlib.
extern "C" [[gnu::visibility("hidden")]] void *
memcpy(void *__restrict dst, const void *__restrict src, size_t count) {
  inline_memcpy(dst, src, count);
  return dst;
}

extern "C" [[gnu::visibility("hidden")]] void *
memmove(void *dst, const void *src, size_t count) {
  inline_memmove(dst, src, count);
  return dst;
}

extern "C" [[gnu::visibility("hidden")]] void *memset(void *dst, int value,
                                                      size_t count) {
  inline_memset(dst, static_cast<uint8_t>(value), count);
  return dst;
}

extern "C" [[gnu::visibility("hidden")]] int
memcmp(const void *lhs, const void *rhs, size_t count) {
  return inline_memcmp(lhs, rhs, count);
}

} // namespace LIBC_NAMESPACE_DECL
