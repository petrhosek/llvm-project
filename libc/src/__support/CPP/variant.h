//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of C++20 cpp::variant, monostate, and visit.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_VARIANT_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_VARIANT_H

#include "src/__support/CPP/limits.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"

#include <stddef.h>

#if __cplusplus >= 202002L
#define LIBC_VARIANT_DTOR_CONSTEXPR constexpr
#else
#define LIBC_VARIANT_DTOR_CONSTEXPR
#endif

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

struct monostate {
  LIBC_INLINE friend constexpr bool operator==(monostate, monostate) noexcept {
    return true;
  }
  LIBC_INLINE friend constexpr bool operator!=(monostate, monostate) noexcept {
    return false;
  }
  LIBC_INLINE friend constexpr bool operator<(monostate, monostate) noexcept {
    return false;
  }
  LIBC_INLINE friend constexpr bool operator<=(monostate, monostate) noexcept {
    return true;
  }
  LIBC_INLINE friend constexpr bool operator>(monostate, monostate) noexcept {
    return false;
  }
  LIBC_INLINE friend constexpr bool operator>=(monostate, monostate) noexcept {
    return true;
  }
};

LIBC_INLINE_VAR constexpr size_t variant_npos = numeric_limits<size_t>::max();

template <typename... Ts> class variant;

template <typename T> struct variant_size;
template <typename T> struct variant_size<const T> : variant_size<T> {};
template <typename... Ts>
struct variant_size<variant<Ts...>> : integral_constant<size_t, sizeof...(Ts)> {
};
template <typename T>
LIBC_INLINE_VAR constexpr size_t variant_size_v = variant_size<T>::value;

template <size_t I, typename T> struct variant_alternative;
template <size_t I, typename T> struct variant_alternative<I, const T> {
  using type = add_const_t<typename variant_alternative<I, T>::type>;
};
template <size_t I, typename Head, typename... Tail>
struct variant_alternative<I, variant<Head, Tail...>>
    : variant_alternative<I - 1, variant<Tail...>> {};
template <typename Head, typename... Tail>
struct variant_alternative<0, variant<Head, Tail...>> {
  using type = Head;
};
template <size_t I, typename T>
using variant_alternative_t = typename variant_alternative<I, T>::type;

namespace variant_detail {

template <typename Target, typename... Ts> struct count_type;
template <typename Target>
struct count_type<Target> : integral_constant<size_t, 0> {};
template <typename Target, typename Head, typename... Tail>
struct count_type<Target, Head, Tail...>
    : integral_constant<size_t, (is_same_v<Target, Head> ? 1 : 0) +
                                    count_type<Target, Tail...>::value> {};

template <typename Target, size_t I, typename... Ts> struct find_index;
template <typename Target, size_t I>
struct find_index<Target, I> : integral_constant<size_t, variant_npos> {};
template <typename Target, size_t I, typename Head, typename... Tail>
struct find_index<Target, I, Head, Tail...>
    : integral_constant<size_t,
                        is_same_v<Target, Head>
                            ? I
                            : find_index<Target, I + 1, Tail...>::value> {};

template <typename T> struct is_in_place_type : false_type {};
template <typename U>
struct is_in_place_type<in_place_type_t<U>> : true_type {};
template <typename T> struct is_in_place_index : false_type {};
template <size_t I>
struct is_in_place_index<in_place_index_t<I>> : true_type {};

// Standard C++20 [variant.ctor] imaginary overload resolution to avoid
// narrowing/boolean conversion ambiguity.
template <typename Ti> struct ArrCheck {
  Ti elem[1];
};

template <size_t I, typename Ti, typename U, typename = void>
struct OverloadCandidate {
  static void test() = delete;
};

template <size_t I, typename Ti, typename U>
struct OverloadCandidate<
    I, Ti, U,
    enable_if_t<!is_void_v<Ti>,
                void_t<decltype(ArrCheck<Ti>{{cpp::declval<U>()}})>>> {
  static integral_constant<size_t, I> test(Ti);
};

template <typename Seq, typename U, typename... Ts> struct OverloadSet;
template <size_t... Is, typename U, typename... Ts>
struct OverloadSet<index_sequence<Is...>, U, Ts...>
    : OverloadCandidate<Is, Ts, U>... {
  using OverloadCandidate<Is, Ts, U>::test...;
};

template <typename U, typename Var, typename = void>
struct AcceptedIndex : integral_constant<size_t, variant_npos> {};

template <typename U, typename... Ts>
struct AcceptedIndex<
    U, variant<Ts...>,
    void_t<decltype(OverloadSet<make_index_sequence<sizeof...(Ts)>, U,
                                Ts...>::test(cpp::declval<U>()))>>
    : decltype(OverloadSet<make_index_sequence<sizeof...(Ts)>, U, Ts...>::test(
          cpp::declval<U>())){};

template <bool TrivDtor, typename... Ts> union VariadicUnion {
  char empty;
  LIBC_INLINE constexpr VariadicUnion() : empty() {}
};

template <typename Head, typename... Tail>
union VariadicUnion<true, Head, Tail...> {
  Head head;
  VariadicUnion<true, Tail...> tail;

  LIBC_INLINE constexpr VariadicUnion() : tail() {}

  template <typename... Args>
  LIBC_INLINE constexpr explicit VariadicUnion(in_place_index_t<0>,
                                               Args &&...args)
      : head(cpp::forward<Args>(args)...) {}

  template <size_t I, typename... Args, enable_if_t<(I > 0), int> = 0>
  LIBC_INLINE constexpr explicit VariadicUnion(in_place_index_t<I>,
                                               Args &&...args)
      : tail(in_place_index<I - 1>, cpp::forward<Args>(args)...) {}

  template <size_t I> LIBC_INLINE constexpr auto &get() & {
    if constexpr (I == 0)
      return head;
    else
      return tail.template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr const auto &get() const & {
    if constexpr (I == 0)
      return head;
    else
      return tail.template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr auto &&get() && {
    if constexpr (I == 0)
      return cpp::move(head);
    else
      return cpp::move(tail).template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr const auto &&get() const && {
    if constexpr (I == 0)
      return cpp::move(head);
    else
      return cpp::move(tail).template get<I - 1>();
  }

  template <size_t I, typename... Args>
  LIBC_INLINE constexpr auto &construct_alt(Args &&...args) {
    if constexpr (I == 0) {
      cpp::construct_at(__builtin_addressof(head), cpp::forward<Args>(args)...);
      return head;
    } else {
      return tail.template construct_alt<I - 1>(cpp::forward<Args>(args)...);
    }
  }
};

template <typename Head, typename... Tail>
union VariadicUnion<false, Head, Tail...> {
  Head head;
  VariadicUnion<false, Tail...> tail;

  LIBC_INLINE constexpr VariadicUnion() : tail() {}
  LIBC_INLINE LIBC_VARIANT_DTOR_CONSTEXPR ~VariadicUnion() {}

  template <typename... Args>
  LIBC_INLINE constexpr explicit VariadicUnion(in_place_index_t<0>,
                                               Args &&...args)
      : head(cpp::forward<Args>(args)...) {}

  template <size_t I, typename... Args, enable_if_t<(I > 0), int> = 0>
  LIBC_INLINE constexpr explicit VariadicUnion(in_place_index_t<I>,
                                               Args &&...args)
      : tail(in_place_index<I - 1>, cpp::forward<Args>(args)...) {}

  template <size_t I> LIBC_INLINE constexpr auto &get() & {
    if constexpr (I == 0)
      return head;
    else
      return tail.template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr const auto &get() const & {
    if constexpr (I == 0)
      return head;
    else
      return tail.template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr auto &&get() && {
    if constexpr (I == 0)
      return cpp::move(head);
    else
      return cpp::move(tail).template get<I - 1>();
  }
  template <size_t I> LIBC_INLINE constexpr const auto &&get() const && {
    if constexpr (I == 0)
      return cpp::move(head);
    else
      return cpp::move(tail).template get<I - 1>();
  }

  template <size_t I, typename... Args>
  LIBC_INLINE constexpr auto &construct_alt(Args &&...args) {
    if constexpr (I == 0) {
      cpp::construct_at(__builtin_addressof(head), cpp::forward<Args>(args)...);
      return head;
    } else {
      return tail.template construct_alt<I - 1>(cpp::forward<Args>(args)...);
    }
  }
};

template <size_t I, size_t N, typename Union>
LIBC_INLINE LIBC_VARIANT_DTOR_CONSTEXPR void destroy_runtime(size_t idx,
                                                             Union &u) {
  if constexpr (I < N) {
    if (idx == I) {
      using Alt = remove_reference_t<decltype(u.template get<I>())>;
      u.template get<I>().~Alt();
      return;
    }
    destroy_runtime<I + 1, N>(idx, u);
  }
}

template <size_t I, size_t N, typename Union>
LIBC_INLINE constexpr void copy_construct_runtime(size_t idx, Union &dst,
                                                  const Union &src) {
  if constexpr (I < N) {
    if (idx == I) {
      dst.template construct_alt<I>(src.template get<I>());
      return;
    }
    copy_construct_runtime<I + 1, N>(idx, dst, src);
  }
}

template <size_t I, size_t N, typename Union>
LIBC_INLINE constexpr void move_construct_runtime(size_t idx, Union &dst,
                                                  Union &src) {
  if constexpr (I < N) {
    if (idx == I) {
      dst.template construct_alt<I>(cpp::move(src.template get<I>()));
      return;
    }
    move_construct_runtime<I + 1, N>(idx, dst, src);
  }
}

template <size_t I, size_t N, typename Union>
LIBC_INLINE constexpr bool equal_runtime(size_t idx, const Union &lhs,
                                         const Union &rhs) {
  if constexpr (I < N) {
    if (idx == I)
      return lhs.template get<I>() == rhs.template get<I>();
    return equal_runtime<I + 1, N>(idx, lhs, rhs);
  }
  return true;
}

template <bool TrivDtor, typename... Ts> struct VariantStorage {
  VariadicUnion<true, Ts...> data;
  size_t idx = 0;

  LIBC_INLINE constexpr VariantStorage() = default;

  template <size_t I, typename... Args>
  LIBC_INLINE constexpr explicit VariantStorage(in_place_index_t<I>,
                                                Args &&...args)
      : data(in_place_index<I>, cpp::forward<Args>(args)...), idx(I) {}

  LIBC_INLINE constexpr VariantStorage(const VariantStorage &) = default;
  LIBC_INLINE constexpr VariantStorage(VariantStorage &&) = default;
  LIBC_INLINE constexpr VariantStorage &
  operator=(const VariantStorage &) = default;
  LIBC_INLINE constexpr VariantStorage &operator=(VariantStorage &&) = default;

  LIBC_INLINE constexpr void reset() { idx = variant_npos; }
};

template <typename... Ts> struct VariantStorage<false, Ts...> {
  VariadicUnion<false, Ts...> data;
  size_t idx = variant_npos;

  LIBC_INLINE constexpr VariantStorage() = default;

  template <size_t I, typename... Args>
  LIBC_INLINE constexpr explicit VariantStorage(in_place_index_t<I>,
                                                Args &&...args)
      : data(in_place_index<I>, cpp::forward<Args>(args)...), idx(I) {}

  LIBC_INLINE constexpr VariantStorage(const VariantStorage &other)
      : data(), idx(other.idx) {
    if (idx != variant_npos)
      copy_construct_runtime<0, sizeof...(Ts)>(idx, data, other.data);
  }

  LIBC_INLINE constexpr VariantStorage(VariantStorage &&other) noexcept(
      (is_nothrow_move_constructible_v<Ts> && ...))
      : data(), idx(other.idx) {
    if (idx != variant_npos)
      move_construct_runtime<0, sizeof...(Ts)>(idx, data, other.data);
  }

  LIBC_INLINE LIBC_VARIANT_DTOR_CONSTEXPR void reset() {
    if (idx != variant_npos) {
      destroy_runtime<0, sizeof...(Ts)>(idx, data);
      idx = variant_npos;
    }
  }

  LIBC_INLINE LIBC_VARIANT_DTOR_CONSTEXPR ~VariantStorage() { reset(); }

  LIBC_INLINE constexpr VariantStorage &operator=(const VariantStorage &other) {
    if (this == &other)
      return *this;
    reset();
    if (other.idx != variant_npos) {
      copy_construct_runtime<0, sizeof...(Ts)>(other.idx, data, other.data);
      idx = other.idx;
    }
    return *this;
  }

  LIBC_INLINE constexpr VariantStorage &operator=(
      VariantStorage &&other) noexcept(((is_nothrow_move_constructible_v<Ts> &&
                                         is_nothrow_move_assignable_v<Ts>) &&
                                        ...)) {
    if (this == &other)
      return *this;
    reset();
    if (other.idx != variant_npos) {
      move_construct_runtime<0, sizeof...(Ts)>(other.idx, data, other.data);
      idx = other.idx;
    }
    return *this;
  }
};

} // namespace variant_detail

template <size_t I, typename... Ts>
LIBC_INLINE constexpr variant_alternative_t<I, variant<Ts...>> &
get(variant<Ts...> &v);
template <size_t I, typename... Ts>
LIBC_INLINE constexpr const variant_alternative_t<I, variant<Ts...>> &
get(const variant<Ts...> &v);
template <size_t I, typename... Ts>
LIBC_INLINE constexpr variant_alternative_t<I, variant<Ts...>> &&
get(variant<Ts...> &&v);
template <size_t I, typename... Ts>
LIBC_INLINE constexpr const variant_alternative_t<I, variant<Ts...>> &&
get(const variant<Ts...> &&v);

template <typename... Ts> class variant {
  static_assert(sizeof...(Ts) > 0,
                "variant must have at least one alternative");
  using FirstAlt = variant_alternative_t<0, variant>;
  LIBC_INLINE_VAR static constexpr bool TRIVIAL_DTOR =
      (is_trivially_destructible_v<Ts> && ...);

  variant_detail::VariantStorage<TRIVIAL_DTOR, Ts...> storage;

  template <size_t I, typename... Us>
  LIBC_INLINE friend constexpr variant_alternative_t<I, variant<Us...>> &
  get(variant<Us...> &);
  template <size_t I, typename... Us>
  LIBC_INLINE friend constexpr const variant_alternative_t<I, variant<Us...>> &
  get(const variant<Us...> &);
  template <size_t I, typename... Us>
  LIBC_INLINE friend constexpr variant_alternative_t<I, variant<Us...>> &&
  get(variant<Us...> &&);
  template <size_t I, typename... Us>
  LIBC_INLINE friend constexpr const variant_alternative_t<I, variant<Us...>> &&
  get(const variant<Us...> &&);

public:
  template <typename T0 = FirstAlt,
            enable_if_t<is_default_constructible_v<T0>, int> = 0>
  LIBC_INLINE constexpr variant() noexcept(
      is_nothrow_default_constructible_v<T0>)
      : storage(in_place_index<0>) {}

  LIBC_INLINE constexpr variant(const variant &) = default;
  LIBC_INLINE constexpr variant(variant &&) = default;
  LIBC_INLINE constexpr variant &operator=(const variant &) = default;
  LIBC_INLINE constexpr variant &operator=(variant &&) = default;

  template <
      typename U,
      enable_if_t<
          !is_same_v<remove_cvref_t<U>, variant> &&
              !variant_detail::is_in_place_type<remove_cvref_t<U>>::value &&
              !variant_detail::is_in_place_index<remove_cvref_t<U>>::value &&
              variant_detail::AcceptedIndex<U, variant>::value != variant_npos,
          int> = 0,
      size_t I = variant_detail::AcceptedIndex<U, variant>::value,
      typename Ti = variant_alternative_t<I, variant>,
      enable_if_t<is_constructible_v<Ti, U>, int> = 0>
  LIBC_INLINE constexpr variant(U &&u) noexcept(
      is_nothrow_constructible_v<Ti, U>)
      : storage(in_place_index<I>, cpp::forward<U>(u)) {}

  template <typename T, typename... Args,
            size_t I = variant_detail::find_index<T, 0, Ts...>::value,
            enable_if_t<variant_detail::count_type<T, Ts...>::value == 1 &&
                            is_constructible_v<T, Args...>,
                        int> = 0>
  LIBC_INLINE constexpr explicit variant(in_place_type_t<T>, Args &&...args)
      : storage(in_place_index<I>, cpp::forward<Args>(args)...) {}

  template <size_t I, typename... Args,
            enable_if_t<(I < sizeof...(Ts)), int> = 0,
            typename Ti = variant_alternative_t<I, variant>,
            enable_if_t<is_constructible_v<Ti, Args...>, int> = 0>
  LIBC_INLINE constexpr explicit variant(in_place_index_t<I>, Args &&...args)
      : storage(in_place_index<I>, cpp::forward<Args>(args)...) {}

  template <typename U,
            enable_if_t<!is_same_v<remove_cvref_t<U>, variant> &&
                            variant_detail::AcceptedIndex<U, variant>::value !=
                                variant_npos,
                        int> = 0,
            size_t I = variant_detail::AcceptedIndex<U, variant>::value,
            typename Ti = variant_alternative_t<I, variant>,
            enable_if_t<is_constructible_v<Ti, U>, int> = 0>
  LIBC_INLINE constexpr variant &operator=(U &&u) {
    emplace<I>(cpp::forward<U>(u));
    return *this;
  }

  template <size_t I, typename... Args,
            enable_if_t<(I < sizeof...(Ts)), int> = 0,
            typename Ti = variant_alternative_t<I, variant>,
            enable_if_t<is_constructible_v<Ti, Args...>, int> = 0>
  LIBC_INLINE constexpr Ti &emplace(Args &&...args) {
    if constexpr (TRIVIAL_DTOR && is_move_assignable_v<Ti>) {
      if (cpp::is_constant_evaluated()) {
        *this = variant(in_place_index<I>, cpp::forward<Args>(args)...);
        return storage.data.template get<I>();
      }
    }
    storage.reset();
    auto &ref =
        storage.data.template construct_alt<I>(cpp::forward<Args>(args)...);
    storage.idx = I;
    return ref;
  }

  template <typename T, typename... Args,
            size_t I = variant_detail::find_index<T, 0, Ts...>::value,
            enable_if_t<variant_detail::count_type<T, Ts...>::value == 1 &&
                            is_constructible_v<T, Args...>,
                        int> = 0>
  LIBC_INLINE constexpr T &emplace(Args &&...args) {
    return emplace<I>(cpp::forward<Args>(args)...);
  }

  LIBC_INLINE constexpr size_t index() const noexcept { return storage.idx; }
  LIBC_INLINE constexpr bool valueless_by_exception() const noexcept {
    return storage.idx == variant_npos;
  }

  LIBC_INLINE friend constexpr bool operator==(const variant &lhs,
                                               const variant &rhs) {
    if (lhs.index() != rhs.index())
      return false;
    if (lhs.valueless_by_exception())
      return true;
    return variant_detail::equal_runtime<0, sizeof...(Ts)>(
        lhs.index(), lhs.storage.data, rhs.storage.data);
  }

  LIBC_INLINE friend constexpr bool operator!=(const variant &lhs,
                                               const variant &rhs) {
    return !(lhs == rhs);
  }
};

template <typename T, typename... Ts>
LIBC_INLINE constexpr bool holds_alternative(const variant<Ts...> &v) noexcept {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return v.index() == variant_detail::find_index<T, 0, Ts...>::value;
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr variant_alternative_t<I, variant<Ts...>> &
get(variant<Ts...> &v) {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (LIBC_UNLIKELY(v.index() != I))
    __builtin_trap();
  return v.storage.data.template get<I>();
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr const variant_alternative_t<I, variant<Ts...>> &
get(const variant<Ts...> &v) {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (LIBC_UNLIKELY(v.index() != I))
    __builtin_trap();
  return v.storage.data.template get<I>();
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr variant_alternative_t<I, variant<Ts...>> &&
get(variant<Ts...> &&v) {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (LIBC_UNLIKELY(v.index() != I))
    __builtin_trap();
  return cpp::move(v.storage.data).template get<I>();
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr const variant_alternative_t<I, variant<Ts...>> &&
get(const variant<Ts...> &&v) {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (LIBC_UNLIKELY(v.index() != I))
    __builtin_trap();
  return cpp::move(v.storage.data).template get<I>();
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr T &get(variant<Ts...> &v) {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get<variant_detail::find_index<T, 0, Ts...>::value>(v);
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr const T &get(const variant<Ts...> &v) {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get<variant_detail::find_index<T, 0, Ts...>::value>(v);
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr T &&get(variant<Ts...> &&v) {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get<variant_detail::find_index<T, 0, Ts...>::value>(cpp::move(v));
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr const T &&get(const variant<Ts...> &&v) {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get<variant_detail::find_index<T, 0, Ts...>::value>(cpp::move(v));
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr add_pointer_t<variant_alternative_t<I, variant<Ts...>>>
get_if(variant<Ts...> *pv) noexcept {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (pv && pv->index() == I)
    return __builtin_addressof(get<I>(*pv));
  return nullptr;
}

template <size_t I, typename... Ts>
LIBC_INLINE constexpr add_pointer_t<
    const variant_alternative_t<I, variant<Ts...>>>
get_if(const variant<Ts...> *pv) noexcept {
  static_assert(I < sizeof...(Ts), "variant index out of bounds");
  if (pv && pv->index() == I)
    return __builtin_addressof(get<I>(*pv));
  return nullptr;
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr add_pointer_t<T> get_if(variant<Ts...> *pv) noexcept {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get_if<variant_detail::find_index<T, 0, Ts...>::value>(pv);
}

template <typename T, typename... Ts>
LIBC_INLINE constexpr add_pointer_t<const T>
get_if(const variant<Ts...> *pv) noexcept {
  static_assert(variant_detail::count_type<T, Ts...>::value == 1,
                "T must occur exactly once in alternatives");
  return get_if<variant_detail::find_index<T, 0, Ts...>::value>(pv);
}

namespace variant_detail {

template <size_t I, size_t N, typename Ret, typename Visitor, typename Variant>
LIBC_INLINE constexpr Ret visit_single(Visitor &&vis, Variant &&var) {
  if constexpr (I < N) {
    if (var.index() == I) {
      if constexpr (is_void_v<Ret>) {
        cpp::invoke(cpp::forward<Visitor>(vis),
                    cpp::get<I>(cpp::forward<Variant>(var)));
        return;
      } else {
        return cpp::invoke(cpp::forward<Visitor>(vis),
                           cpp::get<I>(cpp::forward<Variant>(var)));
      }
    }
    if constexpr (I + 1 < N) {
      return visit_single<I + 1, N, Ret>(cpp::forward<Visitor>(vis),
                                         cpp::forward<Variant>(var));
    } else {
      __builtin_trap();
    }
  } else {
    __builtin_trap();
  }
}

template <typename Ret, typename Visitor, typename FirstVar,
          typename... RestVars>
LIBC_INLINE constexpr Ret visit_multi(Visitor &&vis, FirstVar &&first,
                                      RestVars &&...rest) {
  constexpr size_t N = variant_size_v<remove_cvref_t<FirstVar>>;
  return visit_single<0, N, Ret>(
      [&](auto &&elem) -> Ret {
        if constexpr (sizeof...(RestVars) == 0) {
          if constexpr (is_void_v<Ret>) {
            cpp::invoke(cpp::forward<Visitor>(vis),
                        cpp::forward<decltype(elem)>(elem));
            return;
          } else {
            return cpp::invoke(cpp::forward<Visitor>(vis),
                               cpp::forward<decltype(elem)>(elem));
          }
        } else {
          return visit_multi<Ret>(
              [&](auto &&...tail_elems) -> Ret {
                if constexpr (is_void_v<Ret>) {
                  cpp::invoke(
                      cpp::forward<Visitor>(vis),
                      cpp::forward<decltype(elem)>(elem),
                      cpp::forward<decltype(tail_elems)>(tail_elems)...);
                  return;
                } else {
                  return cpp::invoke(
                      cpp::forward<Visitor>(vis),
                      cpp::forward<decltype(elem)>(elem),
                      cpp::forward<decltype(tail_elems)>(tail_elems)...);
                }
              },
              cpp::forward<RestVars>(rest)...);
        }
      },
      cpp::forward<FirstVar>(first));
}

} // namespace variant_detail

template <typename Visitor>
LIBC_INLINE constexpr decltype(auto) visit(Visitor &&vis) {
  return cpp::invoke(cpp::forward<Visitor>(vis));
}

template <typename Visitor, typename FirstVar, typename... RestVars>
LIBC_INLINE constexpr decltype(auto) visit(Visitor &&vis, FirstVar &&first,
                                           RestVars &&...rest) {
  using Ret =
      invoke_result_t<Visitor, decltype(cpp::get<0>(cpp::declval<FirstVar>())),
                      decltype(cpp::get<0>(cpp::declval<RestVars>()))...>;
  return variant_detail::visit_multi<Ret>(cpp::forward<Visitor>(vis),
                                          cpp::forward<FirstVar>(first),
                                          cpp::forward<RestVars>(rest)...);
}

template <typename R, typename Visitor, typename... Variants>
LIBC_INLINE constexpr R visit(Visitor &&vis, Variants &&...vars) {
  if constexpr (sizeof...(Variants) == 0) {
    if constexpr (is_void_v<R>) {
      cpp::invoke(cpp::forward<Visitor>(vis));
      return;
    } else {
      return cpp::invoke(cpp::forward<Visitor>(vis));
    }
  } else {
    return variant_detail::visit_multi<R>(cpp::forward<Visitor>(vis),
                                          cpp::forward<Variants>(vars)...);
  }
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#undef LIBC_VARIANT_DTOR_CONSTEXPR

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_VARIANT_H
