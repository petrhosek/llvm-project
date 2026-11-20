//===-- A self contained equivalent of std::array ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_ARRAY_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_ARRAY_H

#include "src/__support/CPP/iterator.h" // reverse_iterator
#include "src/__support/CPP/type_traits/integral_constant.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/type_traits/remove_cv.h"
#include "src/__support/CPP/utility/integer_sequence.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include <stddef.h> // For size_t.

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

template <class T, size_t N> struct array {
  T Data[N];
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr T *data() { return Data; }
  LIBC_INLINE constexpr const T *data() const { return Data; }

  LIBC_INLINE constexpr T &front() { return Data[0]; }
  LIBC_INLINE constexpr const T &front() const { return Data[0]; }

  LIBC_INLINE constexpr T &back() { return Data[N - 1]; }
  LIBC_INLINE constexpr const T &back() const { return Data[N - 1]; }

  LIBC_INLINE constexpr T &operator[](size_t Index) { return Data[Index]; }

  LIBC_INLINE constexpr const T &operator[](size_t Index) const {
    return Data[Index];
  }

  LIBC_INLINE constexpr size_t size() const { return N; }

  LIBC_INLINE constexpr bool empty() const { return false; }

  LIBC_INLINE constexpr iterator begin() { return Data; }
  LIBC_INLINE constexpr const_iterator begin() const { return Data; }
  LIBC_INLINE constexpr const_iterator cbegin() const { return begin(); }

  LIBC_INLINE constexpr iterator end() { return Data + N; }
  LIBC_INLINE constexpr const_iterator end() const { return Data + N; }
  LIBC_INLINE constexpr const_iterator cend() const { return end(); }

  LIBC_INLINE constexpr reverse_iterator rbegin() {
    return reverse_iterator{end()};
  }
  LIBC_INLINE constexpr const_reverse_iterator rbegin() const {
    return const_reverse_iterator{end()};
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const {
    return rbegin();
  }

  LIBC_INLINE constexpr reverse_iterator rend() {
    return reverse_iterator{begin()};
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const {
    return const_reverse_iterator{begin()};
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const { return rend(); }

  LIBC_INLINE friend constexpr bool operator==(const array &lhs,
                                               const array &rhs) {
    for (size_t i = 0; i < N; ++i)
      if (!(lhs.Data[i] == rhs.Data[i]))
        return false;
    return true;
  }

  LIBC_INLINE friend constexpr bool operator!=(const array &lhs,
                                               const array &rhs) {
    return !(lhs == rhs);
  }
};

template <class T> struct array<T, 0> {
  using value_type = T;
  using size_type = size_t;
  using difference_type = ptrdiff_t;
  using reference = T &;
  using const_reference = const T &;
  using pointer = T *;
  using const_pointer = const T *;
  using iterator = T *;
  using const_iterator = const T *;
  using reverse_iterator = cpp::reverse_iterator<iterator>;
  using const_reverse_iterator = cpp::reverse_iterator<const_iterator>;

  LIBC_INLINE constexpr T *data() { return nullptr; }
  LIBC_INLINE constexpr const T *data() const { return nullptr; }
  LIBC_INLINE constexpr size_t size() const { return 0; }
  LIBC_INLINE constexpr bool empty() const { return true; }
  LIBC_INLINE constexpr iterator begin() { return nullptr; }
  LIBC_INLINE constexpr const_iterator begin() const { return nullptr; }
  LIBC_INLINE constexpr const_iterator cbegin() const { return nullptr; }
  LIBC_INLINE constexpr iterator end() { return nullptr; }
  LIBC_INLINE constexpr const_iterator end() const { return nullptr; }
  LIBC_INLINE constexpr const_iterator cend() const { return nullptr; }
  LIBC_INLINE constexpr reverse_iterator rbegin() {
    return reverse_iterator{end()};
  }
  LIBC_INLINE constexpr const_reverse_iterator rbegin() const {
    return const_reverse_iterator{end()};
  }
  LIBC_INLINE constexpr const_reverse_iterator crbegin() const {
    return rbegin();
  }
  LIBC_INLINE constexpr reverse_iterator rend() {
    return reverse_iterator{begin()};
  }
  LIBC_INLINE constexpr const_reverse_iterator rend() const {
    return const_reverse_iterator{begin()};
  }
  LIBC_INLINE constexpr const_reverse_iterator crend() const { return rend(); }

  LIBC_INLINE friend constexpr bool operator==(const array &, const array &) {
    return true;
  }
  LIBC_INLINE friend constexpr bool operator!=(const array &, const array &) {
    return false;
  }
};

template <class T, class... U> array(T, U...) -> array<T, 1 + sizeof...(U)>;

namespace detail {
template <class T, size_t N, size_t... Is>
LIBC_INLINE constexpr array<remove_cv_t<T>, N>
to_array_lvalue(T (&a)[N], index_sequence<Is...>) {
  return {{a[Is]...}};
}

template <class T, size_t N, size_t... Is>
LIBC_INLINE constexpr array<remove_cv_t<T>, N>
to_array_rvalue(T (&&a)[N], index_sequence<Is...>) {
  return {{cpp::move(a[Is])...}};
}
} // namespace detail

template <class T, size_t N>
LIBC_INLINE constexpr array<remove_cv_t<T>, N> to_array(T (&a)[N]) {
  return detail::to_array_lvalue(a, make_index_sequence<N>{});
}

template <class T, size_t N>
LIBC_INLINE constexpr array<remove_cv_t<T>, N> to_array(T (&&a)[N]) {
  return detail::to_array_rvalue(cpp::move(a), make_index_sequence<N>{});
}

template <size_t I, class T, size_t N>
LIBC_INLINE constexpr T &get(array<T, N> &a) noexcept {
  static_assert(I < N, "index out of bounds in cpp::get(cpp::array)");
  return a.Data[I];
}

template <size_t I, class T, size_t N>
LIBC_INLINE constexpr const T &get(const array<T, N> &a) noexcept {
  static_assert(I < N, "index out of bounds in cpp::get(const cpp::array)");
  return a.Data[I];
}

template <size_t I, class T, size_t N>
LIBC_INLINE constexpr T &&get(array<T, N> &&a) noexcept {
  static_assert(I < N, "index out of bounds in cpp::get(cpp::array &&)");
  return cpp::move(a.Data[I]);
}

template <size_t I, class T, size_t N>
LIBC_INLINE constexpr const T &&get(const array<T, N> &&a) noexcept {
  static_assert(I < N, "index out of bounds in cpp::get(const cpp::array &&)");
  return static_cast<const T &&>(a.Data[I]);
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

// Structured bindings support for cpp::array<T, N>.
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {
#ifdef _LIBCPP_ABI_NAMESPACE
inline namespace _LIBCPP_ABI_NAMESPACE {
#endif

template <class T> struct tuple_size;
template <size_t I, class T> struct tuple_element;

template <class T, size_t N>
struct tuple_size<LIBC_NAMESPACE::cpp::array<T, N>>
    : LIBC_NAMESPACE::cpp::integral_constant<size_t, N> {};

template <class T, size_t N>
struct tuple_size<const LIBC_NAMESPACE::cpp::array<T, N>>
    : LIBC_NAMESPACE::cpp::integral_constant<size_t, N> {};

template <size_t I, class T, size_t N>
struct tuple_element<I, LIBC_NAMESPACE::cpp::array<T, N>> {
  static_assert(I < N, "index out of bounds in std::tuple_element<cpp::array>");
  using type = T;
};

template <size_t I, class T, size_t N>
struct tuple_element<I, const LIBC_NAMESPACE::cpp::array<T, N>> {
  static_assert(I < N, "index out of bounds in std::tuple_element<cpp::array>");
  using type = const T;
};

#ifdef _LIBCPP_ABI_NAMESPACE
} // namespace _LIBCPP_ABI_NAMESPACE
#endif
} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_ARRAY_H
