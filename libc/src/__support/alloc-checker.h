//===-- Libc specific custom operator new and delete ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_H
#define LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_H

#include "hdr/func/aligned_alloc.h"
#include "hdr/func/malloc.h"
#include "hdr/types/size_t.h"
#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/new.h"
#include "src/__support/CPP/unique_ptr.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/common.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/properties/os.h"

namespace LIBC_NAMESPACE_DECL {

class AllocChecker {
  bool success = false;

  LIBC_INLINE AllocChecker &operator=(bool status) {
    success = status;
    return *this;
  }

public:
  LIBC_INLINE constexpr AllocChecker() = default;

  LIBC_INLINE constexpr operator bool() const { return success; }

  LIBC_INLINE constexpr bool check() const { return success; }

  LIBC_INLINE constexpr void arm(size_t s, bool result) {
    success = (s == 0 || result);
  }

  template <typename T>
  LIBC_INLINE constexpr void arm(size_t s, const T &result) {
    arm(s, static_cast<bool>(result));
  }

  LIBC_INLINE static void *alloc(size_t s, AllocChecker &ac) {
    void *mem = ::malloc(s == 0 ? 1 : s);
    ac = (mem != nullptr);
    return mem;
  }

  LIBC_INLINE static void *aligned_alloc(size_t s, std::align_val_t align,
                                         AllocChecker &ac) {
    const size_t alignment = static_cast<size_t>(align);
    if (alignment == 0 || (alignment & (alignment - 1)) != 0 ||
        s > cpp::numeric_limits<size_t>::max() - (alignment - 1)) {
      ac = false;
      return nullptr;
    }
    const size_t alloc_size =
        s == 0 ? alignment : ((s + alignment - 1) & ~(alignment - 1));
#ifdef LIBC_TARGET_OS_IS_WINDOWS
    void *mem = ::_aligned_malloc(alloc_size, alignment);
#else
    void *mem = ::aligned_alloc(alignment, alloc_size);
#endif
    ac = (mem != nullptr);
    return mem;
  }
};

} // namespace LIBC_NAMESPACE_DECL

// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
LIBC_INLINE void *operator new(size_t size,
                               LIBC_NAMESPACE::AllocChecker &ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::alloc(size, ac);
}

LIBC_INLINE void *operator new(size_t size, std::align_val_t align,
                               LIBC_NAMESPACE::AllocChecker &ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::aligned_alloc(size, align, ac);
}

LIBC_INLINE void *operator new[](size_t size,
                                 LIBC_NAMESPACE::AllocChecker &ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::alloc(size, ac);
}

LIBC_INLINE void *operator new[](size_t size, std::align_val_t align,
                                 LIBC_NAMESPACE::AllocChecker &ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::aligned_alloc(size, align, ac);
}

LIBC_INLINE void *operator new(size_t size,
                               LIBC_NAMESPACE::AllocChecker *ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::alloc(size, *ac);
}

LIBC_INLINE void *operator new(size_t size, std::align_val_t align,
                               LIBC_NAMESPACE::AllocChecker *ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::aligned_alloc(size, align, *ac);
}

LIBC_INLINE void *operator new[](size_t size,
                                 LIBC_NAMESPACE::AllocChecker *ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::alloc(size, *ac);
}

LIBC_INLINE void *operator new[](size_t size, std::align_val_t align,
                                 LIBC_NAMESPACE::AllocChecker *ac) noexcept {
  return LIBC_NAMESPACE::AllocChecker::aligned_alloc(size, align, *ac);
}
// NOLINTEND(llvmlibc-implementation-in-namespace)

namespace LIBC_NAMESPACE_DECL {

template <typename T, typename... Args>
[[nodiscard]] LIBC_INLINE cpp::unique_ptr<T>
make_unique_checked(AllocChecker *ac, Args &&...args) {
  return cpp::unique_ptr<T>(new (*ac) T(cpp::forward<Args>(args)...));
}

template <typename T, typename... Args>
[[nodiscard]] LIBC_INLINE cpp::unique_ptr<T>
make_unique_checked(AllocChecker &ac, Args &&...args) {
  return cpp::unique_ptr<T>(new (ac) T(cpp::forward<Args>(args)...));
}

} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_ALLOC_CHECKER_H
