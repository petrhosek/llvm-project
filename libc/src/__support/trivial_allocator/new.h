//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_NEW_H
#define LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_NEW_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/CPP/new.h"

#include "src/__support/alloc-checker.h"

// This file provides templated overloads of the placement-new operators such
// that `new (allocator, checker) T(...)` or `new (allocator, checker) T[n]`
// work to "heap"-allocate a T or T[n] via an `allocator` that is some kind of
// `BasicLeakyAllocator<...>` object.  It and a required `fbl::AllocChecker`
// are both passed by reference in the `new` expression.
//
// Note that this does not include `operator delete` and `operator delete[]`,
// which have no way to indicate what allocator they were associated with.
// When using trivial allocators, either std::unique_ptr and other smart
// pointer types should not be used for these "heap" pointers at all or else
// the stub-delete library should also be used (and great care taken that there
// are no uses of another allocator that should have a real `operator delete`).

// Forward declaration for <lib/trivial-allocator/basic-leaky-allocator.h>.
namespace LIBC_NAMESPACE_DECL {
namespace trivial_allocator {
template <typename T>
class BasicLeakyAllocator;
}  // namespace trivial_allocator
} // namespace LIBC_NAMESPACE_DECL

template <typename T>
[[nodiscard]] LIBC_INLINE void* operator new(size_t size, LIBC_NAMESPACE::trivial_allocator::BasicLeakyAllocator<T>& allocator,
                                 LIBC_NAMESPACE::AllocChecker& ac) noexcept {
  void* ptr = allocator.allocate(size);
  ac.arm(size, ptr);
  return ptr;
}

template <typename T>
[[nodiscard]] LIBC_INLINE void* operator new[](size_t size,
                                   LIBC_NAMESPACE::trivial_allocator::BasicLeakyAllocator<T>& allocator,
                                   LIBC_NAMESPACE::AllocChecker& ac) noexcept {
  return operator new(size, allocator, ac);
}

template <typename T>
[[nodiscard]] LIBC_INLINE void* operator new(size_t size, std::align_val_t alignment,
                                 LIBC_NAMESPACE::trivial_allocator::BasicLeakyAllocator<T>& allocator,
                                 LIBC_NAMESPACE::AllocChecker& ac) noexcept {
  void* ptr = allocator.allocate(size, static_cast<size_t>(alignment));
  ac.arm(size, ptr);
  return ptr;
}

template <typename T>
[[nodiscard]] LIBC_INLINE void* operator new[](size_t size, std::align_val_t alignment,
                                   LIBC_NAMESPACE::trivial_allocator::BasicLeakyAllocator<T>& allocator,
                                   LIBC_NAMESPACE::AllocChecker& ac) noexcept {
  return operator new(size, alignment, allocator, ac);
}

#endif // LLVM_LIBC_SRC___SUPPORT_TRIVIAL_ALLOCATOR_NEW_H
