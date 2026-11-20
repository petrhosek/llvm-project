//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding placement new and cpp::construct_at utility.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_CONSTRUCT_AT_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_CONSTRUCT_AT_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

#if !defined(LIBC_FULL_BUILD) &&                                               \
    (!defined(__STDC_HOSTED__) || __STDC_HOSTED__) &&                          \
    !__has_include(<llvm-libc-macros/features-macros.h>) &&                    \
    __has_include(<new>)
#include <new>
#if __cplusplus >= 202002L
#if __has_include(<__memory/construct_at.h>)
#include <__memory/construct_at.h>
#define LLVM_LIBC_HAS_STD_CONSTRUCT_AT 1
#elif __has_include(<bits/stl_construct.h>)
#include <bits/stl_construct.h>
#define LLVM_LIBC_HAS_STD_CONSTRUCT_AT 1
#elif __has_include(<memory>)
#include <memory>
#define LLVM_LIBC_HAS_STD_CONSTRUCT_AT 1
#endif
#endif
#else
#ifndef LLVM_LIBC_PLACEMENT_NEW_DEFINED
#define LLVM_LIBC_PLACEMENT_NEW_DEFINED
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
LIBC_INLINE void *operator new(size_t, void *p) noexcept { return p; }
LIBC_INLINE void *operator new[](size_t, void *p) noexcept { return p; }
// NOLINTEND(llvmlibc-implementation-in-namespace)
#endif // LLVM_LIBC_PLACEMENT_NEW_DEFINED

#if __cplusplus >= 202002L
#define LLVM_LIBC_HAS_STD_CONSTRUCT_AT 1
// Clang Sema enables C++20 constexpr union-member activation specifically
// inside ::std::construct_at.
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {
template <class T, class... Args>
LIBC_INLINE constexpr auto construct_at(T *location, Args &&...args)
    -> decltype(::new (static_cast<void *>(location))
                    T(static_cast<Args &&>(args)...)) {
  return ::new (static_cast<void *>(location)) T(static_cast<Args &&>(args)...);
}
} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)
#endif
#endif // __has_include(<new>)

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T, class... Args>
LIBC_INLINE constexpr T *construct_at(T *location, Args &&...args) {
#if defined(LLVM_LIBC_HAS_STD_CONSTRUCT_AT)
  // NOLINTNEXTLINE(llvmlibc-callee-namespace)
  return ::std::construct_at(location, static_cast<Args &&>(args)...);
#else
  return ::new (static_cast<void *>(location)) T(static_cast<Args &&>(args)...);
#endif
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_CONSTRUCT_AT_H
