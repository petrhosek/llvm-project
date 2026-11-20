//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of C++20 three-way comparison categories.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_COMPARE_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_COMPARE_H

#include "src/__support/CPP/type_traits.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#if __cplusplus >= 202002L

#if !defined(LIBC_FULL_BUILD) &&                                               \
    (!defined(__STDC_HOSTED__) || __STDC_HOSTED__) &&                          \
    !__has_include(<llvm-libc-macros/features-macros.h>) &&                    \
    __has_include(<compare>)
#include <compare>
#else

// Clang Sema synthesizes <=> expressions against ::std::strong_ordering,
// ::std::weak_ordering, and ::std::partial_ordering directly.
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {

namespace __libc_cmp_detail {
struct UnspecifiedZero {
  // NOLINTNEXTLINE(google-explicit-constructor)
  LIBC_INLINE consteval UnspecifiedZero(int zero) noexcept {
    if (zero != 0)
      __builtin_trap();
  }
};
} // namespace __libc_cmp_detail

class partial_ordering {
  signed char value;

  LIBC_INLINE explicit constexpr partial_ordering(signed char v) noexcept
      : value(v) {}

public:
  static const partial_ordering less;
  static const partial_ordering equivalent;
  static const partial_ordering greater;
  static const partial_ordering unordered;

  LIBC_INLINE friend constexpr bool
  operator==(partial_ordering, partial_ordering) noexcept = default;

  LIBC_INLINE friend constexpr bool
  operator==(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value == 0;
  }
  LIBC_INLINE friend constexpr bool
  operator<(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value == -1;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value <= 0 && v.value != -127;
  }
  LIBC_INLINE friend constexpr bool
  operator>(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value == 1;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value >= 0;
  }

  LIBC_INLINE friend constexpr bool
  operator<(__libc_cmp_detail::UnspecifiedZero, partial_ordering v) noexcept {
    return v.value == 1;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(__libc_cmp_detail::UnspecifiedZero, partial_ordering v) noexcept {
    return v.value >= 0;
  }
  LIBC_INLINE friend constexpr bool
  operator>(__libc_cmp_detail::UnspecifiedZero, partial_ordering v) noexcept {
    return v.value == -1;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(__libc_cmp_detail::UnspecifiedZero, partial_ordering v) noexcept {
    return v.value <= 0 && v.value != -127;
  }

  LIBC_INLINE friend constexpr partial_ordering
  operator<=>(partial_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v;
  }
  LIBC_INLINE friend constexpr partial_ordering
  operator<=>(__libc_cmp_detail::UnspecifiedZero, partial_ordering v) noexcept {
    if (v.value == -1)
      return partial_ordering::greater;
    if (v.value == 1)
      return partial_ordering::less;
    return v;
  }
};

LIBC_INLINE_VAR constexpr partial_ordering partial_ordering::less(-1);
LIBC_INLINE_VAR constexpr partial_ordering partial_ordering::equivalent(0);
LIBC_INLINE_VAR constexpr partial_ordering partial_ordering::greater(1);
LIBC_INLINE_VAR constexpr partial_ordering partial_ordering::unordered(-127);

class weak_ordering {
  signed char value;

  LIBC_INLINE explicit constexpr weak_ordering(signed char v) noexcept
      : value(v) {}

public:
  static const weak_ordering less;
  static const weak_ordering equivalent;
  static const weak_ordering greater;

  LIBC_INLINE constexpr operator partial_ordering() const noexcept {
    if (value == 0)
      return partial_ordering::equivalent;
    return value < 0 ? partial_ordering::less : partial_ordering::greater;
  }

  LIBC_INLINE friend constexpr bool
  operator==(weak_ordering, weak_ordering) noexcept = default;

  LIBC_INLINE friend constexpr bool
  operator==(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value == 0;
  }
  LIBC_INLINE friend constexpr bool
  operator<(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value < 0;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value <= 0;
  }
  LIBC_INLINE friend constexpr bool
  operator>(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value > 0;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value >= 0;
  }

  LIBC_INLINE friend constexpr bool
  operator<(__libc_cmp_detail::UnspecifiedZero, weak_ordering v) noexcept {
    return 0 < v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(__libc_cmp_detail::UnspecifiedZero, weak_ordering v) noexcept {
    return 0 <= v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator>(__libc_cmp_detail::UnspecifiedZero, weak_ordering v) noexcept {
    return 0 > v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(__libc_cmp_detail::UnspecifiedZero, weak_ordering v) noexcept {
    return 0 >= v.value;
  }

  LIBC_INLINE friend constexpr weak_ordering
  operator<=>(weak_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v;
  }
  LIBC_INLINE friend constexpr weak_ordering
  operator<=>(__libc_cmp_detail::UnspecifiedZero, weak_ordering v) noexcept {
    return weak_ordering(static_cast<signed char>(-v.value));
  }
};

LIBC_INLINE_VAR constexpr weak_ordering weak_ordering::less(-1);
LIBC_INLINE_VAR constexpr weak_ordering weak_ordering::equivalent(0);
LIBC_INLINE_VAR constexpr weak_ordering weak_ordering::greater(1);

class strong_ordering {
  signed char value;

  LIBC_INLINE explicit constexpr strong_ordering(signed char v) noexcept
      : value(v) {}

public:
  static const strong_ordering less;
  static const strong_ordering equal;
  static const strong_ordering equivalent;
  static const strong_ordering greater;

  LIBC_INLINE constexpr operator partial_ordering() const noexcept {
    if (value == 0)
      return partial_ordering::equivalent;
    return value < 0 ? partial_ordering::less : partial_ordering::greater;
  }

  LIBC_INLINE constexpr operator weak_ordering() const noexcept {
    if (value == 0)
      return weak_ordering::equivalent;
    return value < 0 ? weak_ordering::less : weak_ordering::greater;
  }

  LIBC_INLINE friend constexpr bool
  operator==(strong_ordering, strong_ordering) noexcept = default;

  LIBC_INLINE friend constexpr bool
  operator==(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value == 0;
  }
  LIBC_INLINE friend constexpr bool
  operator<(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value < 0;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value <= 0;
  }
  LIBC_INLINE friend constexpr bool
  operator>(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value > 0;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v.value >= 0;
  }

  LIBC_INLINE friend constexpr bool
  operator<(__libc_cmp_detail::UnspecifiedZero, strong_ordering v) noexcept {
    return 0 < v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator<=(__libc_cmp_detail::UnspecifiedZero, strong_ordering v) noexcept {
    return 0 <= v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator>(__libc_cmp_detail::UnspecifiedZero, strong_ordering v) noexcept {
    return 0 > v.value;
  }
  LIBC_INLINE friend constexpr bool
  operator>=(__libc_cmp_detail::UnspecifiedZero, strong_ordering v) noexcept {
    return 0 >= v.value;
  }

  LIBC_INLINE friend constexpr strong_ordering
  operator<=>(strong_ordering v, __libc_cmp_detail::UnspecifiedZero) noexcept {
    return v;
  }
  LIBC_INLINE friend constexpr strong_ordering
  operator<=>(__libc_cmp_detail::UnspecifiedZero, strong_ordering v) noexcept {
    return strong_ordering(static_cast<signed char>(-v.value));
  }
};

LIBC_INLINE_VAR constexpr strong_ordering strong_ordering::less(-1);
LIBC_INLINE_VAR constexpr strong_ordering strong_ordering::equal(0);
LIBC_INLINE_VAR constexpr strong_ordering strong_ordering::equivalent(0);
LIBC_INLINE_VAR constexpr strong_ordering strong_ordering::greater(1);

} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)

#endif // __has_include(<compare>)

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

using std::partial_ordering;
using std::strong_ordering;
using std::weak_ordering;

LIBC_INLINE constexpr bool is_eq(partial_ordering cmp) noexcept {
  return cmp == 0;
}
LIBC_INLINE constexpr bool is_neq(partial_ordering cmp) noexcept {
  return cmp != 0;
}
LIBC_INLINE constexpr bool is_lt(partial_ordering cmp) noexcept {
  return cmp < 0;
}
LIBC_INLINE constexpr bool is_lteq(partial_ordering cmp) noexcept {
  return cmp <= 0;
}
LIBC_INLINE constexpr bool is_gt(partial_ordering cmp) noexcept {
  return cmp > 0;
}
LIBC_INLINE constexpr bool is_gteq(partial_ordering cmp) noexcept {
  return cmp >= 0;
}

namespace compare_detail {
template <typename T, typename Cat>
concept compares_as = is_convertible_v<T, Cat>;
} // namespace compare_detail

template <typename T, typename Cat = partial_ordering>
concept three_way_comparable =
    requires(const remove_reference_t<T> &a, const remove_reference_t<T> &b) {
      { a <=> b } -> compare_detail::compares_as<Cat>;
    };

template <typename T, typename U, typename Cat = partial_ordering>
concept three_way_comparable_with =
    requires(const remove_reference_t<T> &t, const remove_reference_t<U> &u) {
      { t <=> u } -> compare_detail::compares_as<Cat>;
      { u <=> t } -> compare_detail::compares_as<Cat>;
    };

struct compare_three_way {
  using is_transparent = void;

  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      static_cast<T &&>(t) <=> static_cast<U &&>(u);
    }
  LIBC_INLINE constexpr auto operator()(T &&t, U &&u) const {
    return static_cast<T &&>(t) <=> static_cast<U &&>(u);
  }
};

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // __cplusplus >= 202002L

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_COMPARE_H
