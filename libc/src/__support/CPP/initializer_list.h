//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of std::initializer_list.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_INITIALIZER_LIST_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_INITIALIZER_LIST_H

#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

#if !defined(LIBC_FULL_BUILD) &&                                               \
    (!defined(__STDC_HOSTED__) || __STDC_HOSTED__) &&                          \
    !__has_include(<llvm-libc-macros/features-macros.h>) &&                    \
    __has_include(<initializer_list>)
#include <initializer_list>
#else

// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {

template <class E> class initializer_list {
  const E *begin_ = nullptr;
  size_t size_ = 0;

  LIBC_INLINE constexpr initializer_list(const E *b, size_t s) noexcept
      : begin_(b), size_(s) {}

public:
  using value_type = E;
  using reference = const E &;
  using const_reference = const E &;
  using size_type = size_t;
  using iterator = const E *;
  using const_iterator = const E *;

  LIBC_INLINE constexpr initializer_list() noexcept = default;

  LIBC_INLINE constexpr size_t size() const noexcept { return size_; }
  LIBC_INLINE constexpr const E *begin() const noexcept { return begin_; }
  LIBC_INLINE constexpr const E *end() const noexcept { return begin_ + size_; }
};

template <class E>
LIBC_INLINE constexpr const E *begin(initializer_list<E> il) noexcept {
  return il.begin();
}

template <class E>
LIBC_INLINE constexpr const E *end(initializer_list<E> il) noexcept {
  return il.end();
}

} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)

#endif // __has_include(<initializer_list>)

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

using std::initializer_list;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_INITIALIZER_LIST_H
