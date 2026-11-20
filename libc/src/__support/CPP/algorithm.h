//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implementation of algorithms analogous to <algorithm>.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_ALGORITHM_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_ALGORITHM_H

#include "src/__support/CPP/initializer_list.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/macros/attributes.h" // LIBC_INLINE
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T = void> struct plus {
  LIBC_INLINE constexpr T operator()(const T &a, const T &b) const {
    return a + b;
  }
};
template <> struct plus<void> {
  template <class T, class U>
  LIBC_INLINE constexpr auto operator()(T &&a, U &&b) const
      -> decltype(cpp::forward<T>(a) + cpp::forward<U>(b)) {
    return cpp::forward<T>(a) + cpp::forward<U>(b);
  }
};

template <class T = void> struct multiplies {
  LIBC_INLINE constexpr T operator()(const T &a, const T &b) const {
    return a * b;
  }
};
template <> struct multiplies<void> {
  template <class T, class U>
  LIBC_INLINE constexpr auto operator()(T &&a, U &&b) const
      -> decltype(cpp::forward<T>(a) * cpp::forward<U>(b)) {
    return cpp::forward<T>(a) * cpp::forward<U>(b);
  }
};

template <class T = void> struct bit_and {
  LIBC_INLINE constexpr T operator()(const T &a, const T &b) const {
    return a & b;
  }
};
template <> struct bit_and<void> {
  template <class T, class U>
  LIBC_INLINE constexpr auto operator()(T &&a, U &&b) const
      -> decltype(cpp::forward<T>(a) & cpp::forward<U>(b)) {
    return cpp::forward<T>(a) & cpp::forward<U>(b);
  }
};

template <class T = void> struct bit_or {
  LIBC_INLINE constexpr T operator()(const T &a, const T &b) const {
    return a | b;
  }
};
template <> struct bit_or<void> {
  template <class T, class U>
  LIBC_INLINE constexpr auto operator()(T &&a, U &&b) const
      -> decltype(cpp::forward<T>(a) | cpp::forward<U>(b)) {
    return cpp::forward<T>(a) | cpp::forward<U>(b);
  }
};

template <class T = void> struct bit_xor {
  LIBC_INLINE constexpr T operator()(const T &a, const T &b) const {
    return a ^ b;
  }
};
template <> struct bit_xor<void> {
  template <class T, class U>
  LIBC_INLINE constexpr auto operator()(T &&a, U &&b) const
      -> decltype(cpp::forward<T>(a) ^ cpp::forward<U>(b)) {
    return cpp::forward<T>(a) ^ cpp::forward<U>(b);
  }
};

template <class T> LIBC_INLINE constexpr const T &max(const T &a, const T &b) {
  return (a < b) ? b : a;
}

template <class T, class Compare>
LIBC_INLINE constexpr const T &max(const T &a, const T &b, Compare comp) {
  return comp(a, b) ? b : a;
}

template <class T> LIBC_INLINE constexpr T max(initializer_list<T> ilist) {
  const T *best = ilist.begin();
  for (const T *it = ilist.begin() + 1; it != ilist.end(); ++it)
    if (*best < *it)
      best = it;
  return *best;
}

template <class T, class Compare>
LIBC_INLINE constexpr T max(initializer_list<T> ilist, Compare comp) {
  const T *best = ilist.begin();
  for (const T *it = ilist.begin() + 1; it != ilist.end(); ++it)
    if (comp(*best, *it))
      best = it;
  return *best;
}

template <class T> LIBC_INLINE constexpr const T &min(const T &a, const T &b) {
  return (a < b) ? a : b;
}

template <class T, class Compare>
LIBC_INLINE constexpr const T &min(const T &a, const T &b, Compare comp) {
  return comp(b, a) ? b : a;
}

template <class T> LIBC_INLINE constexpr T min(initializer_list<T> ilist) {
  const T *best = ilist.begin();
  for (const T *it = ilist.begin() + 1; it != ilist.end(); ++it)
    if (*it < *best)
      best = it;
  return *best;
}

template <class T, class Compare>
LIBC_INLINE constexpr T min(initializer_list<T> ilist, Compare comp) {
  const T *best = ilist.begin();
  for (const T *it = ilist.begin() + 1; it != ilist.end(); ++it)
    if (comp(*it, *best))
      best = it;
  return *best;
}

template <class T>
LIBC_INLINE constexpr const T &clamp(const T &v, const T &lo, const T &hi) {
  return (v < lo) ? lo : (hi < v) ? hi : v;
}

template <class T, class Compare>
LIBC_INLINE constexpr const T &clamp(const T &v, const T &lo, const T &hi,
                                     Compare comp) {
  return comp(v, lo) ? lo : comp(hi, v) ? hi : v;
}

template <class T> LIBC_INLINE constexpr T abs(T a) { return a < 0 ? -a : a; }

template <class InputIt, class T>
LIBC_INLINE constexpr InputIt find(InputIt first, InputIt last,
                                   const T &value) {
  for (; first != last; ++first)
    if (*first == value)
      return first;
  return last;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr InputIt find_if(InputIt first, InputIt last,
                                      UnaryPred p) {
  for (; first != last; ++first)
    if (p(*first))
      return first;
  return last;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr InputIt find_if_not(InputIt first, InputIt last,
                                          UnaryPred q) {
  for (; first != last; ++first)
    if (!q(*first))
      return first;

  return last;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr bool all_of(InputIt first, InputIt last, UnaryPred p) {
  return find_if_not(first, last, p) == last;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr bool any_of(InputIt first, InputIt last, UnaryPred p) {
  return find_if(first, last, p) != last;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr bool none_of(InputIt first, InputIt last, UnaryPred p) {
  return find_if(first, last, p) == last;
}

template <class InputIt, class T>
LIBC_INLINE constexpr ptrdiff_t count(InputIt first, InputIt last,
                                      const T &value) {
  ptrdiff_t ret = 0;
  for (; first != last; ++first)
    if (*first == value)
      ++ret;
  return ret;
}

template <class InputIt, class UnaryPred>
LIBC_INLINE constexpr ptrdiff_t count_if(InputIt first, InputIt last,
                                         UnaryPred p) {
  ptrdiff_t ret = 0;
  for (; first != last; ++first)
    if (p(*first))
      ++ret;
  return ret;
}

template <class InputIt, class UnaryFunc>
LIBC_INLINE constexpr UnaryFunc for_each(InputIt first, InputIt last,
                                         UnaryFunc f) {
  for (; first != last; ++first)
    f(*first);
  return f;
}

template <class InputIt, class OutputIt>
LIBC_INLINE constexpr OutputIt copy(InputIt first, InputIt last,
                                    OutputIt d_first) {
  for (; first != last; ++first, ++d_first)
    *d_first = *first;
  return d_first;
}

template <class InputIt, class Size, class OutputIt>
LIBC_INLINE constexpr OutputIt copy_n(InputIt first, Size count,
                                      OutputIt result) {
  for (Size i = 0; i < count; ++i, ++first, ++result)
    *result = *first;
  return result;
}

template <class InputIt, class OutputIt>
LIBC_INLINE constexpr OutputIt move(InputIt first, InputIt last,
                                    OutputIt d_first) {
  for (; first != last; ++first, ++d_first)
    *d_first = cpp::move(*first);
  return d_first;
}

template <class ForwardIt, class T>
LIBC_INLINE constexpr void fill(ForwardIt first, ForwardIt last,
                                const T &value) {
  for (; first != last; ++first)
    *first = value;
}

template <class OutputIt, class Size, class T>
LIBC_INLINE constexpr OutputIt fill_n(OutputIt first, Size count,
                                      const T &value) {
  for (Size i = 0; i < count; ++i, ++first)
    *first = value;
  return first;
}

template <class InputIt1, class InputIt2>
LIBC_INLINE constexpr bool equal(InputIt1 first1, InputIt1 last1,
                                 InputIt2 first2) {
  for (; first1 != last1; ++first1, ++first2)
    if (!(*first1 == *first2))
      return false;
  return true;
}

template <class InputIt1, class InputIt2>
LIBC_INLINE constexpr bool equal(InputIt1 first1, InputIt1 last1,
                                 InputIt2 first2, InputIt2 last2) {
  for (; first1 != last1 && first2 != last2; ++first1, ++first2)
    if (!(*first1 == *first2))
      return false;
  return first1 == last1 && first2 == last2;
}

template <typename It, typename T, typename Comp>
LIBC_INLINE constexpr It lower_bound(It first, It last, const T &value,
                                     Comp comp) {
  auto count = last - first;

  while (count > 0) {
    It it = first;
    auto step = count / 2;
    it += step;

    if (comp(*it, value)) {
      first = ++it;
      count -= step + 1;
    } else {
      count = step;
    }
  }
  return first;
}

template <typename It, typename T>
LIBC_INLINE constexpr It lower_bound(It first, It last, const T &value) {
  return lower_bound(first, last, value,
                     [](const auto &a, const auto &b) { return a < b; });
}

template <typename It, typename T, typename Comp>
LIBC_INLINE constexpr It upper_bound(It first, It last, const T &value,
                                     Comp comp) {
  auto count = last - first;

  while (count > 0) {
    It it = first;
    auto step = count / 2;
    it += step;

    if (!comp(value, *it)) {
      first = ++it;
      count -= step + 1;
    } else {
      count = step;
    }
  }
  return first;
}

template <typename It, typename T>
LIBC_INLINE constexpr It upper_bound(It first, It last, const T &value) {
  return upper_bound(first, last, value,
                     [](const auto &a, const auto &b) { return a < b; });
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_ALGORITHM_H
