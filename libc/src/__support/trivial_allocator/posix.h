//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_POSIX_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_POSIX_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "hdr/sys_mman_macros.h"
#include "src/__support/OSUtil/posix_syscalls.h"
#include "hdr/unistd_macros.h"
#include "hdr/types/off_t.h"
#include "hdr/types/ssize_t.h"

#include "src/__support/libc_assert.h"
#include "src/__support/CPP/cstddef.h"
#include "src/__support/CPP/utility.h"

namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {

// trivial::PosixMmap is default-constructible and uses mmap and mprotect to
// meet the Memory API for trivial_allocator::PageAllocator.
class PosixMmap {
 public:
  struct Capability {};

  // It can be constructed with an argument to avoid the sysconf call.
  LIBC_INLINE constexpr explicit PosixMmap(size_t page_size = posix_compat::get_page_size()) : _page_size{page_size} {}

  LIBC_INLINE constexpr PosixMmap(const PosixMmap&) = default;

  LIBC_INLINE constexpr PosixMmap& operator=(const PosixMmap&) = default;

  [[gnu::const]] LIBC_INLINE size_t page_size() const { return _page_size; }

  [[nodiscard]] LIBC_INLINE cpp::pair<void*, Capability> allocate(size_t size) {
    void* result = posix_compat::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    return {result == MAP_FAILED ? nullptr : result, {}};
  }

  LIBC_INLINE void deallocate(Capability capability, void* ptr, size_t size) {
    [[maybe_unused]] int result = posix_compat::munmap(ptr, size);
    LIBC_ASSERT(result == 0);
  }

  LIBC_INLINE void release(Capability capability, void* ptr, size_t size) {}

  LIBC_INLINE void seal(Capability capability, void* ptr, size_t size) {
    [[maybe_unused]] int result = posix_compat::mprotect(ptr, size, PROT_READ);
    LIBC_ASSERT(result == 0);
  }

 private:
  size_t _page_size;
};

}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_POSIX_H
