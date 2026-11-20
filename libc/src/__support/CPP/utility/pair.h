//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding aggregate cpp::pair and cpp::make_pair utilities.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_PAIR_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_PAIR_H

#include "src/__support/CPP/type_traits/decay.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/is_convertible.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/CPP/utility/swap.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

// Defined as an aggregate struct so C++17 structured bindings (`auto [a, b]`)
// use built-in aggregate decomposition without requiring <tuple> or std::
// specializations.
template <typename T1, typename T2> struct pair {
  using first_type = T1;
  using second_type = T2;

  T1 first;
  T2 second;

  template <typename U1, typename U2,
            enable_if_t<(!is_same_v<T1, U1> || !is_same_v<T2, U2>) &&
                            is_convertible_v<const T1 &, U1> &&
                            is_convertible_v<const T2 &, U2>,
                        int> = 0>
  LIBC_INLINE constexpr operator pair<U1, U2>() const & {
    return {static_cast<U1>(first), static_cast<U2>(second)};
  }

  template <typename U1, typename U2,
            enable_if_t<(!is_same_v<T1, U1> || !is_same_v<T2, U2>) &&
                            is_convertible_v<T1 &&, U1> &&
                            is_convertible_v<T2 &&, U2>,
                        int> = 0>
  LIBC_INLINE constexpr operator pair<U1, U2>() && {
    return {static_cast<U1>(cpp::move(first)),
            static_cast<U2>(cpp::move(second))};
  }

  LIBC_INLINE constexpr void swap(pair &other) noexcept {
    using cpp::swap;
    swap(first, other.first);
    swap(second, other.second);
  }

  LIBC_INLINE friend constexpr bool operator==(const pair &lhs,
                                               const pair &rhs) {
    return lhs.first == rhs.first && lhs.second == rhs.second;
  }

  LIBC_INLINE friend constexpr bool operator!=(const pair &lhs,
                                               const pair &rhs) {
    return !(lhs == rhs);
  }

  LIBC_INLINE friend constexpr bool operator<(const pair &lhs,
                                              const pair &rhs) {
    if (lhs.first < rhs.first)
      return true;
    if (rhs.first < lhs.first)
      return false;
    return lhs.second < rhs.second;
  }

  LIBC_INLINE friend constexpr bool operator<=(const pair &lhs,
                                               const pair &rhs) {
    return !(rhs < lhs);
  }

  LIBC_INLINE friend constexpr bool operator>(const pair &lhs,
                                              const pair &rhs) {
    return rhs < lhs;
  }

  LIBC_INLINE friend constexpr bool operator>=(const pair &lhs,
                                               const pair &rhs) {
    return !(lhs < rhs);
  }
};

template <typename T1, typename T2> pair(T1, T2) -> pair<T1, T2>;

template <typename T1, typename T2>
LIBC_INLINE constexpr pair<cpp::decay_t<T1>, cpp::decay_t<T2>>
make_pair(T1 &&x, T2 &&y) {
  return {cpp::forward<T1>(x), cpp::forward<T2>(y)};
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_UTILITY_PAIR_H
