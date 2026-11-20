//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implementation of <functional> analogues (function_ref, reference_wrapper,
/// bind_front, invoke, comparisons, hash).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_FUNCTIONAL_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_FUNCTIONAL_H

#include "hdr/stdint_proxy.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits/decay.h"
#include "src/__support/CPP/type_traits/enable_if.h"
#include "src/__support/CPP/type_traits/invoke.h"
#include "src/__support/CPP/type_traits/is_convertible.h"
#include "src/__support/CPP/type_traits/is_function.h"
#include "src/__support/CPP/type_traits/is_pointer.h"
#include "src/__support/CPP/type_traits/is_same.h"
#include "src/__support/CPP/type_traits/is_void.h"
#include "src/__support/CPP/type_traits/remove_cvref.h"
#include "src/__support/CPP/type_traits/remove_reference.h"
#include "src/__support/CPP/utility/declval.h"
#include "src/__support/CPP/utility/forward.h"
#include "src/__support/CPP/utility/integer_sequence.h"
#include "src/__support/CPP/utility/move.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

struct identity {
  using is_transparent = void;
  template <typename T>
  LIBC_INLINE constexpr T &&operator()(T &&t) const noexcept {
    return cpp::forward<T>(t);
  }
};

template <typename T = void> struct equal_to {
  LIBC_INLINE constexpr bool operator()(const T &lhs, const T &rhs) const {
    return lhs == rhs;
  }
};
template <> struct equal_to<void> {
  using is_transparent = void;
  template <typename T, typename U>
  LIBC_INLINE constexpr auto operator()(T &&lhs, U &&rhs) const
      -> decltype(cpp::forward<T>(lhs) == cpp::forward<U>(rhs)) {
    return cpp::forward<T>(lhs) == cpp::forward<U>(rhs);
  }
};

template <typename T = void> struct less {
  LIBC_INLINE constexpr bool operator()(const T &lhs, const T &rhs) const {
    return lhs < rhs;
  }
};
template <> struct less<void> {
  using is_transparent = void;
  template <typename T, typename U>
  LIBC_INLINE constexpr auto operator()(T &&lhs, U &&rhs) const
      -> decltype(cpp::forward<T>(lhs) < cpp::forward<U>(rhs)) {
    return cpp::forward<T>(lhs) < cpp::forward<U>(rhs);
  }
};

template <typename T = void> struct greater {
  LIBC_INLINE constexpr bool operator()(const T &lhs, const T &rhs) const {
    return lhs > rhs;
  }
};
template <> struct greater<void> {
  using is_transparent = void;
  template <typename T, typename U>
  LIBC_INLINE constexpr auto operator()(T &&lhs, U &&rhs) const
      -> decltype(cpp::forward<T>(lhs) > cpp::forward<U>(rhs)) {
    return cpp::forward<T>(lhs) > cpp::forward<U>(rhs);
  }
};

template <class T> class reference_wrapper {
  T *ptr;

  LIBC_INLINE static constexpr T *fun(T &r) noexcept {
    return __builtin_addressof(r);
  }
  static void fun(T &&) = delete;

public:
  using type = T;

  template <
      class U,
      enable_if_t<!is_same_v<remove_cvref_t<U>, reference_wrapper>, int> = 0,
      typename = decltype(reference_wrapper::fun(cpp::declval<U>()))>
  LIBC_INLINE constexpr reference_wrapper(U &&u) noexcept
      : ptr(reference_wrapper::fun(cpp::forward<U>(u))) {}

  LIBC_INLINE constexpr reference_wrapper(const reference_wrapper &) noexcept =
      default;
  LIBC_INLINE constexpr reference_wrapper &
  operator=(const reference_wrapper &) noexcept = default;

  LIBC_INLINE constexpr operator T &() const noexcept { return *ptr; }
  LIBC_INLINE constexpr T &get() const noexcept { return *ptr; }

  template <class... ArgTypes>
  LIBC_INLINE constexpr decltype(auto) operator()(ArgTypes &&...args) const {
    return cpp::invoke(get(), cpp::forward<ArgTypes>(args)...);
  }
};

template <class T> reference_wrapper(T &) -> reference_wrapper<T>;

template <class T>
LIBC_INLINE constexpr reference_wrapper<T> ref(T &t) noexcept {
  return reference_wrapper<T>(t);
}
template <class T>
LIBC_INLINE constexpr reference_wrapper<T>
ref(reference_wrapper<T> t) noexcept {
  return t;
}
template <class T> void ref(const T &&) = delete;

template <class T>
LIBC_INLINE constexpr reference_wrapper<const T> cref(const T &t) noexcept {
  return reference_wrapper<const T>(t);
}
template <class T>
LIBC_INLINE constexpr reference_wrapper<const T>
cref(reference_wrapper<T> t) noexcept {
  return t;
}
template <class T> void cref(const T &&) = delete;

namespace functional_detail {

template <class Fn, class... BoundArgs> class BindFrontWrapper {
  Fn fn;
  tuple<BoundArgs...> bound;

  template <class Self, size_t... Is, class... CallArgs>
  LIBC_INLINE static constexpr decltype(auto)
  call_impl(Self &&self, index_sequence<Is...>, CallArgs &&...call_args) {
    return cpp::invoke(cpp::forward<Self>(self).fn,
                       cpp::get<Is>(cpp::forward<Self>(self).bound)...,
                       cpp::forward<CallArgs>(call_args)...);
  }

public:
  template <
      class F, class... Args,
      enable_if_t<!is_same_v<remove_cvref_t<F>, BindFrontWrapper>, int> = 0>
  LIBC_INLINE constexpr explicit BindFrontWrapper(F &&f, Args &&...args)
      : fn(cpp::forward<F>(f)), bound(cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr BindFrontWrapper(const BindFrontWrapper &) = default;
  LIBC_INLINE constexpr BindFrontWrapper(BindFrontWrapper &&) = default;
  LIBC_INLINE constexpr BindFrontWrapper &
  operator=(const BindFrontWrapper &) = default;
  LIBC_INLINE constexpr BindFrontWrapper &
  operator=(BindFrontWrapper &&) = default;

  template <class... CallArgs>
  LIBC_INLINE constexpr decltype(auto) operator()(CallArgs &&...args) & {
    return call_impl(*this, make_index_sequence<sizeof...(BoundArgs)>{},
                     cpp::forward<CallArgs>(args)...);
  }

  template <class... CallArgs>
  LIBC_INLINE constexpr decltype(auto) operator()(CallArgs &&...args) const & {
    return call_impl(*this, make_index_sequence<sizeof...(BoundArgs)>{},
                     cpp::forward<CallArgs>(args)...);
  }

  template <class... CallArgs>
  LIBC_INLINE constexpr decltype(auto) operator()(CallArgs &&...args) && {
    return call_impl(cpp::move(*this),
                     make_index_sequence<sizeof...(BoundArgs)>{},
                     cpp::forward<CallArgs>(args)...);
  }

  template <class... CallArgs>
  LIBC_INLINE constexpr decltype(auto) operator()(CallArgs &&...args) const && {
    return call_impl(cpp::move(*this),
                     make_index_sequence<sizeof...(BoundArgs)>{},
                     cpp::forward<CallArgs>(args)...);
  }
};

} // namespace functional_detail

template <class Fn, class... Args>
LIBC_INLINE constexpr functional_detail::BindFrontWrapper<decay_t<Fn>,
                                                          decay_t<Args>...>
bind_front(Fn &&fn, Args &&...args) {
  return functional_detail::BindFrontWrapper<decay_t<Fn>, decay_t<Args>...>(
      cpp::forward<Fn>(fn), cpp::forward<Args>(args)...);
}

template <class Key> struct hash;

namespace hash_detail {
LIBC_INLINE constexpr size_t fnv1a_bytes(const char *data,
                                         size_t len) noexcept {
  if constexpr (sizeof(size_t) == 8) {
    size_t h = static_cast<size_t>(14695981039346656037ULL);
    for (size_t i = 0; i < len; ++i) {
      h ^= static_cast<unsigned char>(data[i]);
      h *= static_cast<size_t>(1099511628211ULL);
    }
    return h;
  } else {
    size_t h = static_cast<size_t>(2166136261U);
    for (size_t i = 0; i < len; ++i) {
      h ^= static_cast<unsigned char>(data[i]);
      h *= static_cast<size_t>(16777619U);
    }
    return h;
  }
}
} // namespace hash_detail

template <> struct hash<bool> {
  LIBC_INLINE constexpr size_t operator()(bool v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<char> {
  LIBC_INLINE constexpr size_t operator()(char v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<signed char> {
  LIBC_INLINE constexpr size_t operator()(signed char v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<unsigned char> {
  LIBC_INLINE constexpr size_t operator()(unsigned char v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<short> {
  LIBC_INLINE constexpr size_t operator()(short v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<unsigned short> {
  LIBC_INLINE constexpr size_t operator()(unsigned short v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<int> {
  LIBC_INLINE constexpr size_t operator()(int v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<unsigned int> {
  LIBC_INLINE constexpr size_t operator()(unsigned int v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<long> {
  LIBC_INLINE constexpr size_t operator()(long v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<unsigned long> {
  LIBC_INLINE constexpr size_t operator()(unsigned long v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<long long> {
  LIBC_INLINE constexpr size_t operator()(long long v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <> struct hash<unsigned long long> {
  LIBC_INLINE constexpr size_t operator()(unsigned long long v) const noexcept {
    return static_cast<size_t>(v);
  }
};

template <class T> struct hash<T *> {
  LIBC_INLINE size_t operator()(T *p) const noexcept {
    return reinterpret_cast<size_t>(p);
  }
};

template <class CharT, class Traits>
struct hash<basic_string_view<CharT, Traits>> {
  LIBC_INLINE constexpr size_t
  operator()(basic_string_view<CharT, Traits> sv) const noexcept {
    return hash_detail::fnv1a_bytes(reinterpret_cast<const char *>(sv.data()),
                                    sv.size() * sizeof(CharT));
  }
};

/// A non-owning reference to a callable, similar to C++26 std::function_ref.
/// This class does not own the callable, so it is not in general safe to
/// store a function_ref.
template <typename Fn> class function_ref;

template <typename Ret, typename... Params> class function_ref<Ret(Params...)> {
  Ret (*callback)(intptr_t callable, Params... params);
  intptr_t callable;

  template <typename Callable>
  LIBC_INLINE static Ret callback_fn(intptr_t callable, Params... params) {
    auto &fn = *reinterpret_cast<Callable *>(callable);
    // Discard the result if Ret is void, and convert it implicitly otherwise.
    // Avoiding an explicit cast lets the compiler diagnose narrowing
    // conversions and discarded [[nodiscard]] results.
    if constexpr (cpp::is_void_v<Ret>)
      fn(cpp::forward<Params>(params)...);
    else
      return fn(cpp::forward<Params>(params)...);
  }

public:
  template <typename Callable>
  LIBC_INLINE function_ref(
      Callable &&callable,
      // This is not the copy-constructor.
      enable_if_t<!cpp::is_same_v<remove_cvref_t<Callable>, function_ref>> * =
          nullptr,
      // Functor must be callable and return a suitable type.
      enable_if_t<cpp::is_void_v<Ret> ||
                  cpp::is_convertible_v<
                      decltype(declval<Callable>()(declval<Params>()...)), Ret>>
          * = nullptr)
      : callback(callback_fn<cpp::remove_reference_t<Callable>>),
        callable(reinterpret_cast<intptr_t>(&callable)) {}

  // Function pointers are stored by value rather than by address so that
  // binding a temporary pointer (e.g. `function_ref<void()> f = &foo;`) does
  // not dangle. Overload resolution prefers this over the forwarding
  // constructor above because it is more specialized.
  template <typename Fn>
  LIBC_INLINE function_ref(
      Fn *fn, enable_if_t<cpp::is_function_v<Fn>> * = nullptr,
      // Function must be callable and return a suitable type.
      enable_if_t<cpp::is_void_v<Ret> ||
                  cpp::is_convertible_v<
                      decltype(declval<Fn *>()(declval<Params>()...)), Ret>> * =
          nullptr)
      : callback(callback_fn<Fn>), callable(reinterpret_cast<intptr_t>(fn)) {}

  // Assigning a callable (as opposed to another function_ref or a function
  // pointer) would most likely leave the function_ref pointing to a destroyed
  // temporary.
  template <typename T, enable_if_t<!cpp::is_same_v<T, function_ref> &&
                                    !cpp::is_pointer_v<T>> * = nullptr>
  function_ref &operator=(T) = delete;

  LIBC_INLINE Ret operator()(Params... params) const {
    return callback(callable, cpp::forward<Params>(params)...);
  }
};

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_FUNCTIONAL_H
