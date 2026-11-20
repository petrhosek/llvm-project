//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// \brief Implementation of C++23-style expected and unexpected utilities.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_EXPECTED_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_EXPECTED_H

#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"

#if __cplusplus >= 202002L
#define LIBC_EXPECTED_DTOR_CONSTEXPR constexpr
#else
#define LIBC_EXPECTED_DTOR_CONSTEXPR
#endif

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

struct unexpect_t {
  LIBC_INLINE explicit constexpr unexpect_t() = default;
};
LIBC_INLINE_VAR constexpr unexpect_t unexpect{};

struct failed {
  LIBC_INLINE friend constexpr bool operator==(failed, failed) noexcept {
    return true;
  }
  LIBC_INLINE friend constexpr bool operator!=(failed, failed) noexcept {
    return false;
  }
};

template <class E> class unexpected {
  E val;

public:
  LIBC_INLINE constexpr unexpected(const unexpected &) = default;
  LIBC_INLINE constexpr unexpected(unexpected &&) = default;
  LIBC_INLINE constexpr unexpected &operator=(const unexpected &) = default;
  LIBC_INLINE constexpr unexpected &operator=(unexpected &&) = default;

  template <class Err = E,
            enable_if_t<!is_same_v<remove_cvref_t<Err>, unexpected> &&
                            !is_same_v<remove_cvref_t<Err>, in_place_t> &&
                            is_constructible_v<E, Err>,
                        int> = 0>
  LIBC_INLINE constexpr explicit unexpected(Err &&e)
      : val(cpp::forward<Err>(e)) {}

  template <class... Args, enable_if_t<is_constructible_v<E, Args...>, int> = 0>
  LIBC_INLINE constexpr explicit unexpected(in_place_t, Args &&...args)
      : val(cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr E &error() & noexcept { return val; }
  LIBC_INLINE constexpr const E &error() const & noexcept { return val; }
  LIBC_INLINE constexpr E &&error() && noexcept { return cpp::move(val); }
  LIBC_INLINE constexpr const E &&error() const && noexcept {
    return cpp::move(val);
  }

  template <class E2>
  LIBC_INLINE friend constexpr bool operator==(const unexpected &lhs,
                                               const unexpected<E2> &rhs) {
    return lhs.error() == rhs.error();
  }
  template <class E2>
  LIBC_INLINE friend constexpr bool operator!=(const unexpected &lhs,
                                               const unexpected<E2> &rhs) {
    return !(lhs.error() == rhs.error());
  }
};

template <class E> unexpected(E) -> unexpected<E>;

template <class T, class E> class expected;

namespace expected_detail {

template <class T> struct is_unexpected : false_type {};
template <class E> struct is_unexpected<unexpected<E>> : true_type {};

template <class T, class E,
          bool TrivDtor =
              is_trivially_destructible_v<T> && is_trivially_destructible_v<E>>
struct ExpectedStorage {
  union {
    T exp;
    E unexp;
  };
  bool is_expected;

  template <class... Args>
  LIBC_INLINE constexpr explicit ExpectedStorage(in_place_t, Args &&...args)
      : exp(cpp::forward<Args>(args)...), is_expected(true) {}

  template <class... Args>
  LIBC_INLINE constexpr explicit ExpectedStorage(unexpect_t, Args &&...args)
      : unexp(cpp::forward<Args>(args)...), is_expected(false) {}

  LIBC_INLINE constexpr ExpectedStorage(const ExpectedStorage &) = default;
  LIBC_INLINE constexpr ExpectedStorage(ExpectedStorage &&) = default;
  LIBC_INLINE constexpr ExpectedStorage &
  operator=(const ExpectedStorage &) = default;
  LIBC_INLINE constexpr ExpectedStorage &
  operator=(ExpectedStorage &&) = default;
};

template <class T, class E> struct ExpectedStorage<T, E, false> {
  union {
    char dummy;
    T exp;
    E unexp;
  };
  bool is_expected;

  template <class... Args>
  LIBC_INLINE constexpr explicit ExpectedStorage(in_place_t, Args &&...args)
      : exp(cpp::forward<Args>(args)...), is_expected(true) {}

  template <class... Args>
  LIBC_INLINE constexpr explicit ExpectedStorage(unexpect_t, Args &&...args)
      : unexp(cpp::forward<Args>(args)...), is_expected(false) {}

  LIBC_INLINE constexpr ExpectedStorage(const ExpectedStorage &other)
      : dummy(), is_expected(other.is_expected) {
    if (is_expected)
      cpp::construct_at(&exp, other.exp);
    else
      cpp::construct_at(&unexp, other.unexp);
  }

  LIBC_INLINE constexpr ExpectedStorage(ExpectedStorage &&other) noexcept(
      is_nothrow_move_constructible_v<T> && is_nothrow_move_constructible_v<E>)
      : dummy(), is_expected(other.is_expected) {
    if (is_expected)
      cpp::construct_at(&exp, cpp::move(other.exp));
    else
      cpp::construct_at(&unexp, cpp::move(other.unexp));
  }

  LIBC_INLINE LIBC_EXPECTED_DTOR_CONSTEXPR void destroy() {
    if (is_expected)
      exp.~T();
    else
      unexp.~E();
  }

  LIBC_INLINE LIBC_EXPECTED_DTOR_CONSTEXPR ~ExpectedStorage() { destroy(); }

  LIBC_INLINE constexpr ExpectedStorage &
  operator=(const ExpectedStorage &other) {
    if (this == &other)
      return *this;
    if (is_expected && other.is_expected) {
      exp = other.exp;
    } else if (!is_expected && !other.is_expected) {
      unexp = other.unexp;
    } else {
      destroy();
      is_expected = other.is_expected;
      if (is_expected)
        cpp::construct_at(&exp, other.exp);
      else
        cpp::construct_at(&unexp, other.unexp);
    }
    return *this;
  }

  LIBC_INLINE constexpr ExpectedStorage &operator=(ExpectedStorage &&other) {
    if (this == &other)
      return *this;
    if (is_expected && other.is_expected) {
      exp = cpp::move(other.exp);
    } else if (!is_expected && !other.is_expected) {
      unexp = cpp::move(other.unexp);
    } else {
      destroy();
      is_expected = other.is_expected;
      if (is_expected)
        cpp::construct_at(&exp, cpp::move(other.exp));
      else
        cpp::construct_at(&unexp, cpp::move(other.unexp));
    }
    return *this;
  }
};

template <class E, bool TrivDtor = is_trivially_destructible_v<E>>
struct VoidExpectedStorage {
  union {
    char dummy;
    E unexp;
  };
  bool is_expected;

  LIBC_INLINE constexpr VoidExpectedStorage() : dummy(), is_expected(true) {}

  template <class... Args>
  LIBC_INLINE constexpr explicit VoidExpectedStorage(unexpect_t, Args &&...args)
      : unexp(cpp::forward<Args>(args)...), is_expected(false) {}

  LIBC_INLINE constexpr VoidExpectedStorage(const VoidExpectedStorage &) =
      default;
  LIBC_INLINE constexpr VoidExpectedStorage(VoidExpectedStorage &&) = default;
  LIBC_INLINE constexpr VoidExpectedStorage &
  operator=(const VoidExpectedStorage &) = default;
  LIBC_INLINE constexpr VoidExpectedStorage &
  operator=(VoidExpectedStorage &&) = default;
};

template <class E> struct VoidExpectedStorage<E, false> {
  union {
    char dummy;
    E unexp;
  };
  bool is_expected;

  LIBC_INLINE constexpr VoidExpectedStorage() : dummy(), is_expected(true) {}

  template <class... Args>
  LIBC_INLINE constexpr explicit VoidExpectedStorage(unexpect_t, Args &&...args)
      : unexp(cpp::forward<Args>(args)...), is_expected(false) {}

  LIBC_INLINE constexpr VoidExpectedStorage(const VoidExpectedStorage &other)
      : dummy(), is_expected(other.is_expected) {
    if (!is_expected)
      cpp::construct_at(&unexp, other.unexp);
  }

  LIBC_INLINE constexpr VoidExpectedStorage(
      VoidExpectedStorage &&other) noexcept(is_nothrow_move_constructible_v<E>)
      : dummy(), is_expected(other.is_expected) {
    if (!is_expected)
      cpp::construct_at(&unexp, cpp::move(other.unexp));
  }

  LIBC_INLINE LIBC_EXPECTED_DTOR_CONSTEXPR void destroy() {
    if (!is_expected)
      unexp.~E();
  }

  LIBC_INLINE LIBC_EXPECTED_DTOR_CONSTEXPR ~VoidExpectedStorage() { destroy(); }

  LIBC_INLINE constexpr VoidExpectedStorage &
  operator=(const VoidExpectedStorage &other) {
    if (this == &other)
      return *this;
    if (!is_expected && !other.is_expected) {
      unexp = other.unexp;
    } else {
      destroy();
      is_expected = other.is_expected;
      if (!is_expected)
        cpp::construct_at(&unexp, other.unexp);
    }
    return *this;
  }

  LIBC_INLINE constexpr VoidExpectedStorage &
  operator=(VoidExpectedStorage &&other) {
    if (this == &other)
      return *this;
    if (!is_expected && !other.is_expected) {
      unexp = cpp::move(other.unexp);
    } else {
      destroy();
      is_expected = other.is_expected;
      if (!is_expected)
        cpp::construct_at(&unexp, cpp::move(other.unexp));
    }
    return *this;
  }
};

struct ok_void_t {
  template <class E>
  LIBC_INLINE constexpr operator expected<void, E>() const noexcept;
};

template <class V> class ok_value_t {
  V val;

public:
  template <class U,
            enable_if_t<!is_same_v<remove_cvref_t<U>, ok_value_t>, int> = 0>
  LIBC_INLINE constexpr explicit ok_value_t(U &&u) : val(cpp::forward<U>(u)) {}

  template <class T, class E, enable_if_t<is_constructible_v<T, V &&>, int> = 0>
  LIBC_INLINE constexpr operator expected<T, E>() && {
    return expected<T, E>(in_place, cpp::move(val));
  }

  template <class T, class E,
            enable_if_t<is_constructible_v<T, const V &>, int> = 0>
  LIBC_INLINE constexpr operator expected<T, E>() const & {
    return expected<T, E>(in_place, val);
  }
};

} // namespace expected_detail

LIBC_INLINE constexpr expected_detail::ok_void_t ok() noexcept { return {}; }

template <class V>
LIBC_INLINE constexpr expected_detail::ok_value_t<decay_t<V>> ok(V &&v) {
  return expected_detail::ok_value_t<decay_t<V>>(cpp::forward<V>(v));
}

template <class T, class E> class expected {
  expected_detail::ExpectedStorage<T, E> storage;

public:
  using value_type = T;
  using error_type = E;
  using unexpected_type = unexpected<E>;

  template <class U = T, enable_if_t<is_default_constructible_v<U>, int> = 0>
  LIBC_INLINE constexpr expected() : storage(in_place) {}

  LIBC_INLINE constexpr expected(const expected &) = default;
  LIBC_INLINE constexpr expected(expected &&) = default;
  LIBC_INLINE constexpr expected &operator=(const expected &) = default;
  LIBC_INLINE constexpr expected &operator=(expected &&) = default;

  template <class U = T,
            enable_if_t<
                !is_same_v<remove_cvref_t<U>, in_place_t> &&
                    !is_same_v<remove_cvref_t<U>, unexpect_t> &&
                    !is_same_v<remove_cvref_t<U>, expected> &&
                    !expected_detail::is_unexpected<remove_cvref_t<U>>::value &&
                    is_constructible_v<T, U> && is_convertible_v<U, T>,
                int> = 0>
  LIBC_INLINE constexpr expected(U &&v)
      : storage(in_place, cpp::forward<U>(v)) {}

  template <class U = T,
            enable_if_t<
                !is_same_v<remove_cvref_t<U>, in_place_t> &&
                    !is_same_v<remove_cvref_t<U>, unexpect_t> &&
                    !is_same_v<remove_cvref_t<U>, expected> &&
                    !expected_detail::is_unexpected<remove_cvref_t<U>>::value &&
                    is_constructible_v<T, U> && !is_convertible_v<U, T>,
                int> = 0>
  LIBC_INLINE constexpr explicit expected(U &&v)
      : storage(in_place, cpp::forward<U>(v)) {}

  template <class G, enable_if_t<is_constructible_v<E, const G &> &&
                                     is_convertible_v<const G &, E>,
                                 int> = 0>
  LIBC_INLINE constexpr expected(const unexpected<G> &u)
      : storage(unexpect, u.error()) {}

  template <class G, enable_if_t<is_constructible_v<E, const G &> &&
                                     !is_convertible_v<const G &, E>,
                                 int> = 0>
  LIBC_INLINE constexpr explicit expected(const unexpected<G> &u)
      : storage(unexpect, u.error()) {}

  template <
      class G,
      enable_if_t<is_constructible_v<E, G> && is_convertible_v<G, E>, int> = 0>
  LIBC_INLINE constexpr expected(unexpected<G> &&u)
      : storage(unexpect, cpp::move(u.error())) {}

  template <
      class G,
      enable_if_t<is_constructible_v<E, G> && !is_convertible_v<G, E>, int> = 0>
  LIBC_INLINE constexpr explicit expected(unexpected<G> &&u)
      : storage(unexpect, cpp::move(u.error())) {}

  template <class... Args, enable_if_t<is_constructible_v<T, Args...>, int> = 0>
  LIBC_INLINE constexpr explicit expected(in_place_t, Args &&...args)
      : storage(in_place, cpp::forward<Args>(args)...) {}

  template <class... Args, enable_if_t<is_constructible_v<E, Args...>, int> = 0>
  LIBC_INLINE constexpr explicit expected(unexpect_t, Args &&...args)
      : storage(unexpect, cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr bool has_value() const noexcept {
    return storage.is_expected;
  }

  LIBC_INLINE constexpr explicit operator bool() const noexcept {
    return storage.is_expected;
  }

  LIBC_INLINE constexpr T &value() & {
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
    return storage.exp;
  }
  LIBC_INLINE constexpr const T &value() const & {
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
    return storage.exp;
  }
  LIBC_INLINE constexpr T &&value() && {
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.exp);
  }
  LIBC_INLINE constexpr const T &&value() const && {
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.exp);
  }

  LIBC_INLINE constexpr E &error() & {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return storage.unexp;
  }
  LIBC_INLINE constexpr const E &error() const & {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return storage.unexp;
  }
  LIBC_INLINE constexpr E &&error() && {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.unexp);
  }
  LIBC_INLINE constexpr const E &&error() const && {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.unexp);
  }

  LIBC_INLINE constexpr T &operator*() & {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return storage.exp;
  }
  LIBC_INLINE constexpr const T &operator*() const & {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return storage.exp;
  }
  LIBC_INLINE constexpr T &&operator*() && {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return cpp::move(storage.exp);
  }
  LIBC_INLINE constexpr const T &&operator*() const && {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return cpp::move(storage.exp);
  }

  LIBC_INLINE constexpr T *operator->() {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return &storage.exp;
  }
  LIBC_INLINE constexpr const T *operator->() const {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
    return &storage.exp;
  }

  template <class U>
  LIBC_INLINE constexpr T value_or(U &&default_value) const & {
    return storage.is_expected ? storage.exp
                               : static_cast<T>(cpp::forward<U>(default_value));
  }
  template <class U> LIBC_INLINE constexpr T value_or(U &&default_value) && {
    return storage.is_expected ? cpp::move(storage.exp)
                               : static_cast<T>(cpp::forward<U>(default_value));
  }
};

template <class E> class expected<void, E> {
  expected_detail::VoidExpectedStorage<E> storage;

public:
  using value_type = void;
  using error_type = E;
  using unexpected_type = unexpected<E>;

  LIBC_INLINE constexpr expected() = default;
  LIBC_INLINE constexpr expected(in_place_t) : storage() {}
  LIBC_INLINE constexpr expected(const expected &) = default;
  LIBC_INLINE constexpr expected(expected &&) = default;
  LIBC_INLINE constexpr expected &operator=(const expected &) = default;
  LIBC_INLINE constexpr expected &operator=(expected &&) = default;

  template <class G, enable_if_t<is_constructible_v<E, const G &> &&
                                     is_convertible_v<const G &, E>,
                                 int> = 0>
  LIBC_INLINE constexpr expected(const unexpected<G> &u)
      : storage(unexpect, u.error()) {}

  template <class G, enable_if_t<is_constructible_v<E, const G &> &&
                                     !is_convertible_v<const G &, E>,
                                 int> = 0>
  LIBC_INLINE constexpr explicit expected(const unexpected<G> &u)
      : storage(unexpect, u.error()) {}

  template <
      class G,
      enable_if_t<is_constructible_v<E, G> && is_convertible_v<G, E>, int> = 0>
  LIBC_INLINE constexpr expected(unexpected<G> &&u)
      : storage(unexpect, cpp::move(u.error())) {}

  template <
      class G,
      enable_if_t<is_constructible_v<E, G> && !is_convertible_v<G, E>, int> = 0>
  LIBC_INLINE constexpr explicit expected(unexpected<G> &&u)
      : storage(unexpect, cpp::move(u.error())) {}

  template <class... Args, enable_if_t<is_constructible_v<E, Args...>, int> = 0>
  LIBC_INLINE constexpr explicit expected(unexpect_t, Args &&...args)
      : storage(unexpect, cpp::forward<Args>(args)...) {}

  LIBC_INLINE constexpr bool has_value() const noexcept {
    return storage.is_expected;
  }

  LIBC_INLINE constexpr explicit operator bool() const noexcept {
    return storage.is_expected;
  }

  LIBC_INLINE constexpr void value() const {
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
  }

  LIBC_INLINE constexpr E &error() & {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return storage.unexp;
  }
  LIBC_INLINE constexpr const E &error() const & {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return storage.unexp;
  }
  LIBC_INLINE constexpr E &&error() && {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.unexp);
  }
  LIBC_INLINE constexpr const E &&error() const && {
    if (LIBC_UNLIKELY(storage.is_expected))
      __builtin_trap();
    return cpp::move(storage.unexp);
  }

  LIBC_INLINE constexpr void operator*() const {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.is_expected))
      __builtin_trap();
#endif
  }
};

namespace expected_detail {
template <class E>
LIBC_INLINE constexpr ok_void_t::operator expected<void, E>() const noexcept {
  return expected<void, E>();
}
} // namespace expected_detail

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#undef LIBC_EXPECTED_DTOR_CONSTEXPR

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_EXPECTED_H
