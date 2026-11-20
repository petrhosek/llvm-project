//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Tuple utility.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_TUPLE_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_TUPLE_H

#include "src/__support/CPP/type_traits/add_cv.h"
#include "src/__support/CPP/type_traits/decay.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/invoke.h"
#include "src/__support/CPP/type_traits/is_assignable.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/type_traits/remove_cvref.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/integer_sequence.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

namespace internal {
struct ignore_t {
  template <typename T>
  LIBC_INLINE constexpr const ignore_t &operator=(T &&) const noexcept {
    return *this;
  }
};
} // namespace internal

LIBC_INLINE_VAR constexpr internal::ignore_t ignore{};

template <typename... Ts> struct tuple;
template <> struct tuple<> {
  LIBC_INLINE friend constexpr bool operator==(const tuple &, const tuple &) {
    return true;
  }
  LIBC_INLINE friend constexpr bool operator!=(const tuple &, const tuple &) {
    return false;
  }
};

template <typename Head, typename... Tail>
struct tuple<Head, Tail...> : tuple<Tail...> {
  Head head;

  LIBC_INLINE constexpr tuple() = default;
  LIBC_INLINE constexpr tuple(const tuple &) = default;
  LIBC_INLINE constexpr tuple(tuple &&) = default;
  LIBC_INLINE constexpr tuple &operator=(const tuple &) = default;
  LIBC_INLINE constexpr tuple &operator=(tuple &&) = default;

  template <typename OHead, typename... OTail,
            enable_if_t<sizeof...(OTail) == sizeof...(Tail) &&
                            !is_same_v<remove_cvref_t<OHead>, tuple>,
                        int> = 0>
  LIBC_INLINE constexpr tuple(OHead &&h, OTail &&...t)
      : tuple<Tail...>(cpp::forward<OTail>(t)...),
        head(cpp::forward<OHead>(h)) {}

  template <typename OHead, typename... OTail,
            enable_if_t<sizeof...(OTail) == sizeof...(Tail) &&
                            !is_same_v<tuple<OHead, OTail...>, tuple> &&
                            is_assignable_v<Head &, const OHead &> &&
                            (is_assignable_v<Tail &, const OTail &> && ...),
                        int> = 0>
  LIBC_INLINE constexpr tuple &operator=(const tuple<OHead, OTail...> &other) {
    head = other.get_head();
    this->get_tail() = other.get_tail();
    return *this;
  }

  template <typename OHead, typename... OTail,
            enable_if_t<sizeof...(OTail) == sizeof...(Tail) &&
                            !is_same_v<tuple<OHead, OTail...>, tuple> &&
                            is_assignable_v<Head &, OHead> &&
                            (is_assignable_v<Tail &, OTail> && ...),
                        int> = 0>
  LIBC_INLINE constexpr tuple &operator=(tuple<OHead, OTail...> &&other) {
    head = cpp::forward<OHead>(other.get_head());
    this->get_tail() = cpp::move(other.get_tail());
    return *this;
  }

  LIBC_INLINE constexpr Head &get_head() & { return head; }
  LIBC_INLINE constexpr const Head &get_head() const & { return head; }
  LIBC_INLINE constexpr Head &&get_head() && {
    return static_cast<Head &&>(head);
  }
  LIBC_INLINE constexpr const Head &&get_head() const && {
    return static_cast<const Head &&>(head);
  }

  LIBC_INLINE constexpr tuple<Tail...> &get_tail() & { return *this; }
  LIBC_INLINE constexpr const tuple<Tail...> &get_tail() const & {
    return *this;
  }
  LIBC_INLINE constexpr tuple<Tail...> &&get_tail() && {
    return static_cast<tuple<Tail...> &&>(*this);
  }
  LIBC_INLINE constexpr const tuple<Tail...> &&get_tail() const && {
    return static_cast<const tuple<Tail...> &&>(*this);
  }

  LIBC_INLINE friend constexpr bool operator==(const tuple &lhs,
                                               const tuple &rhs) {
    return lhs.head == rhs.head && lhs.get_tail() == rhs.get_tail();
  }
  LIBC_INLINE friend constexpr bool operator!=(const tuple &lhs,
                                               const tuple &rhs) {
    return !(lhs == rhs);
  }
};

template <typename... Ts> tuple(Ts...) -> tuple<Ts...>;

template <typename... Ts> LIBC_INLINE constexpr auto make_tuple(Ts &&...args) {
  return tuple<cpp::decay_t<Ts>...>(cpp::forward<Ts>(args)...);
}

template <typename... Ts> LIBC_INLINE constexpr auto tie(Ts &...args) noexcept {
  return tuple<Ts &...>(args...);
}

template <typename... Ts>
LIBC_INLINE constexpr tuple<Ts &&...> forward_as_tuple(Ts &&...args) noexcept {
  return tuple<Ts &&...>(cpp::forward<Ts>(args)...);
}

template <size_t Idx, typename Head, typename... Tail>
LIBC_INLINE constexpr decltype(auto) get(tuple<Head, Tail...> &t) {
  if constexpr (Idx == 0)
    return t.get_head();
  else
    return get<Idx - 1>(t.get_tail());
}
template <size_t Idx, typename Head, typename... Tail>
LIBC_INLINE constexpr decltype(auto) get(const tuple<Head, Tail...> &t) {
  if constexpr (Idx == 0)
    return t.get_head();
  else
    return get<Idx - 1>(t.get_tail());
}
template <size_t Idx, typename Head, typename... Tail>
LIBC_INLINE constexpr decltype(auto) get(tuple<Head, Tail...> &&t) {
  if constexpr (Idx == 0)
    return static_cast<Head &&>(t.get_head());
  else
    return get<Idx - 1>(static_cast<tuple<Tail...> &&>(t.get_tail()));
}
template <size_t Idx, typename Head, typename... Tail>
LIBC_INLINE constexpr decltype(auto) get(const tuple<Head, Tail...> &&t) {
  if constexpr (Idx == 0)
    return static_cast<const Head &&>(t.get_head());
  else
    return get<Idx - 1>(static_cast<const tuple<Tail...> &&>(t.get_tail()));
}

template <typename Target, typename Head, typename... Tail>
LIBC_INLINE constexpr Target &get(tuple<Head, Tail...> &t) {
  if constexpr (is_same_v<Target, Head>)
    return t.get_head();
  else
    return get<Target>(t.get_tail());
}
template <typename Target, typename Head, typename... Tail>
LIBC_INLINE constexpr const Target &get(const tuple<Head, Tail...> &t) {
  if constexpr (is_same_v<Target, Head>)
    return t.get_head();
  else
    return get<Target>(t.get_tail());
}

template <typename T> struct tuple_size;
template <typename... Ts> struct tuple_size<tuple<Ts...>> {
  LIBC_INLINE_VAR static constexpr size_t value = sizeof...(Ts);
};
template <typename T> struct tuple_size<const T> {
  LIBC_INLINE_VAR static constexpr size_t value = tuple_size<T>::value;
};
template <typename T>
LIBC_INLINE_VAR constexpr size_t tuple_size_v = tuple_size<T>::value;

template <size_t Idx, typename T> struct tuple_element;
template <size_t Idx, typename Head, typename... Tail>
struct tuple_element<Idx, tuple<Head, Tail...>>
    : tuple_element<Idx - 1, tuple<Tail...>> {};
template <typename Head, typename... Tail>
struct tuple_element<0, tuple<Head, Tail...>> {
  using type = Head;
};
template <size_t Idx, typename T> struct tuple_element<Idx, const T> {
  using type = add_const_t<typename tuple_element<Idx, T>::type>;
};
template <size_t Idx, typename T>
using tuple_element_t = typename tuple_element<Idx, T>::type;

namespace internal {
template <typename Fn, typename Tuple, size_t... Is>
LIBC_INLINE constexpr decltype(auto) apply_impl(Fn &&fn, Tuple &&t,
                                                cpp::index_sequence<Is...>) {
  return cpp::invoke(cpp::forward<Fn>(fn), get<Is>(cpp::forward<Tuple>(t))...);
}

template <typename Tuple, size_t... Is>
LIBC_INLINE constexpr auto tuple_cat_one(Tuple &&t,
                                         cpp::index_sequence<Is...>) {
  using RT = remove_cvref_t<Tuple>;
  return tuple<tuple_element_t<Is, RT>...>(get<Is>(cpp::forward<Tuple>(t))...);
}

template <typename TupleA, typename TupleB, size_t... Idx, size_t... J>
LIBC_INLINE constexpr auto tuple_cat_two(TupleA &&a, TupleB &&b,
                                         cpp::index_sequence<Idx...>,
                                         cpp::index_sequence<J...>) {
  using RA = remove_cvref_t<TupleA>;
  using RB = remove_cvref_t<TupleB>;
  return tuple<tuple_element_t<Idx, RA>..., tuple_element_t<J, RB>...>(
      get<Idx>(cpp::forward<TupleA>(a))..., get<J>(cpp::forward<TupleB>(b))...);
}

template <typename First, typename Second, typename... Rest>
LIBC_INLINE constexpr auto tuple_cat_impl(First &&f, Second &&s,
                                          Rest &&...rest) {
  auto concat = tuple_cat_two(
      cpp::forward<First>(f), cpp::forward<Second>(s),
      cpp::make_index_sequence<tuple_size_v<remove_cvref_t<First>>>{},
      cpp::make_index_sequence<tuple_size_v<remove_cvref_t<Second>>>{});
  if constexpr (sizeof...(Rest) > 0)
    return tuple_cat_impl(cpp::move(concat), cpp::forward<Rest>(rest)...);
  else
    return concat;
}
} // namespace internal

template <typename Fn, typename Tuple>
LIBC_INLINE constexpr decltype(auto) apply(Fn &&fn, Tuple &&t) {
  return internal::apply_impl(
      cpp::forward<Fn>(fn), cpp::forward<Tuple>(t),
      cpp::make_index_sequence<tuple_size_v<remove_cvref_t<Tuple>>>{});
}

LIBC_INLINE constexpr tuple<> tuple_cat() noexcept { return {}; }

template <typename First, typename... Rest>
LIBC_INLINE constexpr auto tuple_cat(First &&first, Rest &&...rest) {
  if constexpr (sizeof...(Rest) == 0)
    return internal::tuple_cat_one(
        cpp::forward<First>(first),
        cpp::make_index_sequence<tuple_size_v<remove_cvref_t<First>>>{});
  else
    return internal::tuple_cat_impl(cpp::forward<First>(first),
                                    cpp::forward<Rest>(rest)...);
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

// Standard namespace definitions required for structured binding support.
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {
#ifdef _LIBCPP_ABI_NAMESPACE
inline namespace _LIBCPP_ABI_NAMESPACE {
#endif

template <class T> struct tuple_size;
template <size_t Idx, class T> struct tuple_element;

template <typename... Ts>
struct tuple_size<LIBC_NAMESPACE::cpp::tuple<Ts...>>
    : LIBC_NAMESPACE::cpp::tuple_size<LIBC_NAMESPACE::cpp::tuple<Ts...>> {};

template <typename... Ts>
struct tuple_size<const LIBC_NAMESPACE::cpp::tuple<Ts...>>
    : LIBC_NAMESPACE::cpp::tuple_size<const LIBC_NAMESPACE::cpp::tuple<Ts...>> {
};

template <size_t Idx, typename... Ts>
struct tuple_element<Idx, LIBC_NAMESPACE::cpp::tuple<Ts...>>
    : LIBC_NAMESPACE::cpp::tuple_element<Idx,
                                         LIBC_NAMESPACE::cpp::tuple<Ts...>> {};

template <size_t Idx, typename... Ts>
struct tuple_element<Idx, const LIBC_NAMESPACE::cpp::tuple<Ts...>>
    : LIBC_NAMESPACE::cpp::tuple_element<
          Idx, const LIBC_NAMESPACE::cpp::tuple<Ts...>> {};

#ifdef _LIBCPP_ABI_NAMESPACE
} // namespace _LIBCPP_ABI_NAMESPACE
#endif
} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_TUPLE_H
