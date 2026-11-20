//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Standalone implementation of iterator utilities and C++20 iterator concepts.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_ITERATOR_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_ITERATOR_H

#include <stddef.h> // For ptrdiff_t

#include "hdr/types/size_t.h"
#include "src/__support/CPP/type_traits/add_pointer.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/is_convertible.h"
#include "src/__support/CPP/type_traits/is_integral.h"
#include "src/__support/CPP/type_traits/is_object.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/type_traits/is_signed.h"
#include "src/__support/CPP/type_traits/remove_cv.h"
#include "src/__support/CPP/type_traits/remove_cvref.h"
#include "src/__support/CPP/type_traits/void_t.h"
#include "src/__support/CPP/utility/declval.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

struct input_iterator_tag {};
struct output_iterator_tag {};
struct forward_iterator_tag : input_iterator_tag {};
struct bidirectional_iterator_tag : forward_iterator_tag {};
struct random_access_iterator_tag : bidirectional_iterator_tag {};
struct contiguous_iterator_tag : random_access_iterator_tag {};

namespace iterator_detail {

template <typename Iter, typename = void> struct pointer_member {
  using type = void;
};
template <typename Iter>
struct pointer_member<Iter, void_t<typename Iter::pointer>> {
  using type = typename Iter::pointer;
};

template <typename Iter, typename = void> struct iterator_traits_impl {};

template <typename Iter>
struct iterator_traits_impl<
    Iter, void_t<typename Iter::difference_type, typename Iter::value_type,
                 typename Iter::reference, typename Iter::iterator_category>> {
  using difference_type = typename Iter::difference_type;
  using value_type = typename Iter::value_type;
  using pointer = typename pointer_member<Iter>::type;
  using reference = typename Iter::reference;
  using iterator_category = typename Iter::iterator_category;
};

} // namespace iterator_detail

template <typename T>
struct iterator_traits : iterator_detail::iterator_traits_impl<T> {};

template <typename T> struct iterator_traits<T *> {
  using difference_type = ptrdiff_t;
  using value_type = remove_cv_t<T>;
  using pointer = T *;
  using reference = T &;
  using iterator_category = random_access_iterator_tag;
  using iterator_concept = contiguous_iterator_tag;
};

template <typename Iter> class reverse_iterator {
  Iter current;

public:
  using iterator_type = Iter;
  using difference_type = typename iterator_traits<Iter>::difference_type;
  using value_type = typename iterator_traits<Iter>::value_type;
  using pointer = typename iterator_traits<Iter>::pointer;
  using reference = typename iterator_traits<Iter>::reference;
  using iterator_category = typename iterator_traits<Iter>::iterator_category;

  LIBC_INLINE constexpr reverse_iterator() : current() {}
  LIBC_INLINE constexpr explicit reverse_iterator(Iter it) : current(it) {}

  template <typename Other,
            cpp::enable_if_t<!cpp::is_same_v<Iter, Other> &&
                                 cpp::is_convertible_v<const Other &, Iter>,
                             int> = 0>
  LIBC_INLINE constexpr reverse_iterator(const reverse_iterator<Other> &other)
      : current(other.base()) {}

  template <typename Other,
            cpp::enable_if_t<!cpp::is_same_v<Iter, Other> &&
                                 cpp::is_convertible_v<const Other &, Iter>,
                             int> = 0>
  LIBC_INLINE constexpr explicit reverse_iterator(const Other &it)
      : current(it) {}

  LIBC_INLINE constexpr iterator_type base() const { return current; }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator==(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() == rhs.base())) {
    return lhs.base() == rhs.base();
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator!=(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() != rhs.base())) {
    return lhs.base() != rhs.base();
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator<(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() > rhs.base())) {
    return lhs.base() > rhs.base();
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator<=(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() >= rhs.base())) {
    return lhs.base() >= rhs.base();
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator>(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() < rhs.base())) {
    return lhs.base() < rhs.base();
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator>=(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(static_cast<bool>(lhs.base() <= rhs.base())) {
    return lhs.base() <= rhs.base();
  }

  LIBC_INLINE constexpr reference operator*() const {
    Iter tmp = current;
    return *--tmp;
  }

  LIBC_INLINE constexpr auto operator->() const {
    Iter tmp = current;
    --tmp;
    if constexpr (is_object_v<Iter>)
      return tmp;
    else
      return __builtin_addressof(*tmp);
  }

  LIBC_INLINE constexpr reference operator[](difference_type n) const {
    return *(*this + n);
  }

  LIBC_INLINE constexpr reverse_iterator &operator--() {
    ++current;
    return *this;
  }

  LIBC_INLINE constexpr reverse_iterator operator--(int) {
    reverse_iterator tmp(*this);
    ++current;
    return tmp;
  }

  LIBC_INLINE constexpr reverse_iterator &operator++() {
    --current;
    return *this;
  }

  LIBC_INLINE constexpr reverse_iterator operator++(int) {
    reverse_iterator tmp(*this);
    --current;
    return tmp;
  }

  LIBC_INLINE constexpr reverse_iterator operator+(difference_type n) const {
    return reverse_iterator(current - n);
  }

  LIBC_INLINE constexpr reverse_iterator &operator+=(difference_type n) {
    current -= n;
    return *this;
  }

  LIBC_INLINE constexpr reverse_iterator operator-(difference_type n) const {
    return reverse_iterator(current + n);
  }

  LIBC_INLINE constexpr reverse_iterator &operator-=(difference_type n) {
    current += n;
    return *this;
  }

  template <typename Other>
  LIBC_INLINE friend constexpr auto
  operator-(const reverse_iterator &lhs, const reverse_iterator<Other> &rhs)
      -> decltype(rhs.base() - lhs.base()) {
    return rhs.base() - lhs.base();
  }
};

template <typename Iter>
LIBC_INLINE constexpr reverse_iterator<Iter> make_reverse_iterator(Iter i) {
  return reverse_iterator<Iter>(i);
}

namespace cpp_internal {

template <typename It>
LIBC_INLINE constexpr auto distance(It first, It last,
                                    random_access_iterator_tag) {
  return last - first;
}

template <typename It>
LIBC_INLINE constexpr ptrdiff_t distance(It first, It last,
                                         input_iterator_tag) {
  ptrdiff_t n = 0;
  for (; first != last; ++first)
    ++n;
  return n;
}

template <typename It, typename Diff>
LIBC_INLINE constexpr void advance(It &it, Diff n, random_access_iterator_tag) {
  it += n;
}

template <typename It, typename Diff>
LIBC_INLINE constexpr void advance(It &it, Diff n, bidirectional_iterator_tag) {
  if (n >= 0) {
    while (n-- > 0)
      ++it;
  } else {
    while (n++ < 0)
      --it;
  }
}

template <typename It, typename Diff>
LIBC_INLINE constexpr void advance(It &it, Diff n, input_iterator_tag) {
  while (n-- > 0)
    ++it;
}

} // namespace cpp_internal

template <typename It> LIBC_INLINE constexpr auto distance(It first, It last) {
  return cpp_internal::distance(
      first, last, typename iterator_traits<It>::iterator_category{});
}

template <typename It, typename Diff>
LIBC_INLINE constexpr void advance(It &it, Diff n) {
  cpp_internal::advance(it, n,
                        typename iterator_traits<It>::iterator_category{});
}

template <typename It>
LIBC_INLINE constexpr It
next(It it, typename iterator_traits<It>::difference_type n = 1) {
  cpp::advance(it, n);
  return it;
}

template <typename It>
LIBC_INLINE constexpr It
prev(It it, typename iterator_traits<It>::difference_type n = 1) {
  cpp::advance(it, -n);
  return it;
}

template <typename C>
LIBC_INLINE constexpr auto begin(C &c) -> decltype(c.begin()) {
  return c.begin();
}
template <typename C>
LIBC_INLINE constexpr auto begin(const C &c) -> decltype(c.begin()) {
  return c.begin();
}
template <typename T, size_t N>
LIBC_INLINE constexpr T *begin(T (&arr)[N]) noexcept {
  return arr;
}

template <typename C>
LIBC_INLINE constexpr auto end(C &c) -> decltype(c.end()) {
  return c.end();
}
template <typename C>
LIBC_INLINE constexpr auto end(const C &c) -> decltype(c.end()) {
  return c.end();
}
template <typename T, size_t N>
LIBC_INLINE constexpr T *end(T (&arr)[N]) noexcept {
  return arr + N;
}

template <typename C>
LIBC_INLINE constexpr auto cbegin(const C &c) -> decltype(cpp::begin(c)) {
  return cpp::begin(c);
}
template <typename C>
LIBC_INLINE constexpr auto cend(const C &c) -> decltype(cpp::end(c)) {
  return cpp::end(c);
}

template <typename C>
LIBC_INLINE constexpr auto rbegin(C &c) -> decltype(c.rbegin()) {
  return c.rbegin();
}
template <typename C>
LIBC_INLINE constexpr auto rbegin(const C &c) -> decltype(c.rbegin()) {
  return c.rbegin();
}
template <typename T, size_t N>
LIBC_INLINE constexpr reverse_iterator<T *> rbegin(T (&arr)[N]) noexcept {
  return reverse_iterator<T *>(arr + N);
}

template <typename C>
LIBC_INLINE constexpr auto rend(C &c) -> decltype(c.rend()) {
  return c.rend();
}
template <typename C>
LIBC_INLINE constexpr auto rend(const C &c) -> decltype(c.rend()) {
  return c.rend();
}
template <typename T, size_t N>
LIBC_INLINE constexpr reverse_iterator<T *> rend(T (&arr)[N]) noexcept {
  return reverse_iterator<T *>(arr);
}

template <typename C>
LIBC_INLINE constexpr auto size(const C &c) -> decltype(c.size()) {
  return c.size();
}
template <typename T, size_t N>
LIBC_INLINE constexpr size_t size(const T (&)[N]) noexcept {
  return N;
}

template <typename C>
LIBC_INLINE constexpr auto empty(const C &c) -> decltype(c.empty()) {
  return c.empty();
}
template <typename T, size_t N>
LIBC_INLINE constexpr bool empty(const T (&)[N]) noexcept {
  return false;
}

template <typename C>
LIBC_INLINE constexpr auto data(C &c) -> decltype(c.data()) {
  return c.data();
}
template <typename C>
LIBC_INLINE constexpr auto data(const C &c) -> decltype(c.data()) {
  return c.data();
}
template <typename T, size_t N>
LIBC_INLINE constexpr T *data(T (&arr)[N]) noexcept {
  return arr;
}

#if __cplusplus >= 202002L

namespace iterator_concept_detail {
template <typename T, typename = void> struct iter_value_impl {
  using type = typename iterator_traits<remove_cvref_t<T>>::value_type;
};
template <typename T>
struct iter_value_impl<T, void_t<typename remove_cvref_t<T>::value_type>> {
  using type = typename remove_cvref_t<T>::value_type;
};

template <typename T, typename = void> struct iter_diff_impl {
  using type = ptrdiff_t;
};
template <typename T>
struct iter_diff_impl<
    T, void_t<typename iterator_traits<remove_cvref_t<T>>::difference_type>> {
  using type = typename iterator_traits<remove_cvref_t<T>>::difference_type;
};
template <typename T>
  requires requires(const remove_cvref_t<T> &a, const remove_cvref_t<T> &b) {
    a - b;
  } && (!requires {
             typename iterator_traits<remove_cvref_t<T>>::difference_type;
           })
struct iter_diff_impl<T, void> {
  using type = decltype(cpp::declval<const remove_cvref_t<T> &>() -
                        cpp::declval<const remove_cvref_t<T> &>());
};
} // namespace iterator_concept_detail

template <typename T>
using iter_value_t = typename iterator_concept_detail::iter_value_impl<T>::type;

template <typename T> using iter_reference_t = decltype(*cpp::declval<T &>());

template <typename T>
using iter_difference_t =
    typename iterator_concept_detail::iter_diff_impl<T>::type;

namespace iterator_concept_detail {
template <typename T, typename U>
concept same_as_impl = is_same_v<T, U> && is_same_v<U, T>;

template <typename From, typename To>
concept convertible_to_impl = is_convertible_v<From, To>;
} // namespace iterator_concept_detail

template <typename I>
concept weakly_incrementable = requires(I i) {
  typename iter_difference_t<I>;
  requires is_integral_v<iter_difference_t<I>> &&
               is_signed_v<iter_difference_t<I>>;
  { ++i } -> iterator_concept_detail::same_as_impl<I &>;
  i++;
};

template <typename In>
concept indirectly_readable = requires(const remove_cvref_t<In> in) {
  typename iter_value_t<In>;
  typename iter_reference_t<In>;
  *in;
};

template <typename I>
concept input_or_output_iterator =
    requires(I i) { *i; } && weakly_incrementable<I>;

template <typename S, typename I>
concept sentinel_for =
    input_or_output_iterator<I> &&
    requires(const remove_cvref_t<I> &i, const remove_cvref_t<S> &s) {
      { i == s } -> iterator_concept_detail::convertible_to_impl<bool>;
    };

template <typename I>
concept input_iterator = input_or_output_iterator<I> && indirectly_readable<I>;

template <typename I>
concept forward_iterator =
    input_iterator<I> && sentinel_for<I, I> && requires(I i) {
      { i++ } -> iterator_concept_detail::convertible_to_impl<const I &>;
    };

template <typename I>
concept bidirectional_iterator = forward_iterator<I> && requires(I i) {
  { --i } -> iterator_concept_detail::same_as_impl<I &>;
  { i-- } -> iterator_concept_detail::convertible_to_impl<const I &>;
};

template <typename I>
concept random_access_iterator =
    bidirectional_iterator<I> &&
    requires(I i, const I j, const iter_difference_t<I> n) {
      { i += n } -> iterator_concept_detail::same_as_impl<I &>;
      { j + n } -> iterator_concept_detail::same_as_impl<I>;
      { n + j } -> iterator_concept_detail::same_as_impl<I>;
      { i -= n } -> iterator_concept_detail::same_as_impl<I &>;
      { j - n } -> iterator_concept_detail::same_as_impl<I>;
      { j - j } -> iterator_concept_detail::same_as_impl<iter_difference_t<I>>;
      { j[n] } -> iterator_concept_detail::same_as_impl<iter_reference_t<I>>;
      { j < j } -> iterator_concept_detail::convertible_to_impl<bool>;
      { j > j } -> iterator_concept_detail::convertible_to_impl<bool>;
      { j <= j } -> iterator_concept_detail::convertible_to_impl<bool>;
      { j >= j } -> iterator_concept_detail::convertible_to_impl<bool>;
    };

template <typename I>
concept contiguous_iterator = random_access_iterator<I>;

#endif // __cplusplus >= 202002L

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_ITERATOR_H
