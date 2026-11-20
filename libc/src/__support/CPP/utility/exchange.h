//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding cpp::exchange and cpp::as_const utilities.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_EXCHANGE_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_EXCHANGE_H

#include "src/__support/CPP/type_traits/add_cv.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T, class U = T>
LIBC_INLINE constexpr T exchange(T &obj, U &&new_value) {
  T old_value = cpp::move(obj);
  obj = cpp::forward<U>(new_value);
  return old_value;
}

template <class T>
LIBC_INLINE constexpr add_const_t<T> &as_const(T &t) noexcept {
  return t;
}

template <class T> void as_const(const T &&) = delete;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_EXCHANGE_H
