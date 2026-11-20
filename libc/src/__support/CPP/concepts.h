//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of C++20 core language concepts.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_CONCEPTS_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_CONCEPTS_H

#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/swap.h"
#include "src/__support/macros/config.h"

#if __cplusplus >= 202002L

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

namespace concepts_detail {
template <typename T, typename U>
concept same_helper = is_same_v<T, U>;
} // namespace concepts_detail

template <typename T, typename U>
concept same_as =
    concepts_detail::same_helper<T, U> && concepts_detail::same_helper<U, T>;

template <typename Derived, typename Base>
concept derived_from =
    is_base_of_v<Base, Derived> &&
    is_convertible_v<const volatile Derived *, const volatile Base *>;

template <typename From, typename To>
concept convertible_to = is_convertible_v<From, To> &&
                         requires { static_cast<To>(cpp::declval<From>()); };

template <typename T>
concept integral = is_integral_v<T>;

template <typename T>
concept signed_integral = integral<T> && is_signed_v<T>;

template <typename T>
concept unsigned_integral = integral<T> && !signed_integral<T>;

template <typename T>
concept floating_point = is_floating_point_v<T>;

template <typename LHS, typename RHS>
concept assignable_from =
    is_lvalue_reference_v<LHS> && requires(LHS lhs, RHS &&rhs) {
      { lhs = cpp::forward<RHS>(rhs) } -> same_as<LHS>;
    };

template <typename T>
concept destructible = is_destructible_v<T>;

template <typename T, typename... Args>
concept constructible_from = destructible<T> && is_constructible_v<T, Args...>;

template <typename T>
concept default_initializable =
    constructible_from<T> && requires { T{}; } && requires { ::new T; };

template <typename T>
concept move_constructible = constructible_from<T, T> && convertible_to<T, T>;

template <typename T>
concept copy_constructible =
    move_constructible<T> && constructible_from<T, T &> &&
    convertible_to<T &, T> && constructible_from<T, const T &> &&
    convertible_to<const T &, T> && constructible_from<T, const T> &&
    convertible_to<const T, T>;

namespace swappable_detail {
using cpp::swap;
template <typename T>
concept can_swap = requires(T &a, T &b) { swap(a, b); };
} // namespace swappable_detail

template <typename T>
concept swappable = swappable_detail::can_swap<T>;

namespace concepts_detail {
template <typename B>
concept boolean_testable = convertible_to<B, bool> && requires(B &&b) {
  { !cpp::forward<B>(b) } -> convertible_to<bool>;
};

template <typename T, typename U>
concept weakly_equality_comparable_with =
    requires(const remove_reference_t<T> &t, const remove_reference_t<U> &u) {
      { t == u } -> boolean_testable;
      { t != u } -> boolean_testable;
      { u == t } -> boolean_testable;
      { u != t } -> boolean_testable;
    };
} // namespace concepts_detail

template <typename T>
concept equality_comparable =
    concepts_detail::weakly_equality_comparable_with<T, T>;

template <typename T, typename U>
concept equality_comparable_with =
    equality_comparable<T> && equality_comparable<U> &&
    concepts_detail::weakly_equality_comparable_with<T, U>;

template <typename T>
concept totally_ordered =
    equality_comparable<T> &&
    requires(const remove_reference_t<T> &a, const remove_reference_t<T> &b) {
      { a < b } -> concepts_detail::boolean_testable;
      { a > b } -> concepts_detail::boolean_testable;
      { a <= b } -> concepts_detail::boolean_testable;
      { a >= b } -> concepts_detail::boolean_testable;
    };

template <typename T>
concept movable = is_object_v<T> && move_constructible<T> &&
                  assignable_from<T &, T> && swappable<T>;

template <typename T>
concept copyable =
    copy_constructible<T> && movable<T> && assignable_from<T &, T &> &&
    assignable_from<T &, const T &> && assignable_from<T &, const T>;

template <typename T>
concept semiregular = copyable<T> && default_initializable<T>;

template <typename T>
concept regular = semiregular<T> && equality_comparable<T>;

template <typename F, typename... Args>
concept invocable = requires(F &&f, Args &&...args) {
  cpp::invoke(cpp::forward<F>(f), cpp::forward<Args>(args)...);
};

template <typename F, typename... Args>
concept regular_invocable = invocable<F, Args...>;

template <typename F, typename... Args>
concept predicate =
    regular_invocable<F, Args...> &&
    concepts_detail::boolean_testable<invoke_result_t<F, Args...>>;

template <typename R, typename T, typename U>
concept relation = predicate<R, T, T> && predicate<R, U, U> &&
                   predicate<R, T, U> && predicate<R, U, T>;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // __cplusplus >= 202002L

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_CONCEPTS_H
