//===-- Standalone implementation of std::optional --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_OPTIONAL_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_OPTIONAL_H

#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"
#include "src/__support/macros/optimization.h"

#if __cplusplus >= 202002L
#define LIBC_OPTIONAL_DTOR_CONSTEXPR constexpr
#else
#define LIBC_OPTIONAL_DTOR_CONSTEXPR
#endif

namespace LIBC_NAMESPACE_DECL {
namespace cpp {

// Trivial nullopt_t struct.
struct nullopt_t {
  LIBC_INLINE constexpr explicit nullopt_t() = default;
};

// nullopt that can be used and returned.
LIBC_INLINE_VAR constexpr nullopt_t nullopt{};

namespace optional_detail {

template <typename U, bool IsTrivDtor = is_trivially_destructible_v<U>>
struct OptionalDestructorBase {
  union {
    char empty;
    U stored_value;
  };
  bool in_use = false;

  LIBC_INLINE constexpr OptionalDestructorBase() noexcept : empty() {}

  template <typename... Args>
  LIBC_INLINE constexpr explicit OptionalDestructorBase(in_place_t,
                                                        Args &&...args)
      : stored_value(forward<Args>(args)...), in_use(true) {}

  LIBC_INLINE constexpr void reset() { in_use = false; }
};

template <typename U> struct OptionalDestructorBase<U, false> {
  union {
    char empty;
    U stored_value;
  };
  bool in_use = false;

  LIBC_INLINE LIBC_OPTIONAL_DTOR_CONSTEXPR ~OptionalDestructorBase() {
    reset();
  }

  LIBC_INLINE constexpr OptionalDestructorBase() noexcept : empty() {}

  template <typename... Args>
  LIBC_INLINE constexpr explicit OptionalDestructorBase(in_place_t,
                                                        Args &&...args)
      : stored_value(forward<Args>(args)...), in_use(true) {}

  LIBC_INLINE constexpr void reset() {
    if (in_use)
      stored_value.~U();
    in_use = false;
  }
};

template <typename U, int Kind = (is_trivially_destructible_v<U> &&
                                  is_trivially_copy_constructible_v<U>)
                                     ? 2
                                 : is_copy_constructible_v<U> ? 1
                                                              : 0>
struct OptionalCopyBase : OptionalDestructorBase<U> {
  using OptionalDestructorBase<U>::OptionalDestructorBase;
};

template <typename U>
struct OptionalCopyBase<U, 1> : OptionalDestructorBase<U> {
  using OptionalDestructorBase<U>::OptionalDestructorBase;
  LIBC_INLINE constexpr OptionalCopyBase() = default;
  LIBC_INLINE constexpr OptionalCopyBase(const OptionalCopyBase &other) {
    if (other.in_use) {
      construct_at(&this->stored_value, other.stored_value);
      this->in_use = true;
    }
  }
  LIBC_INLINE constexpr OptionalCopyBase(OptionalCopyBase &&) = default;
  LIBC_INLINE constexpr OptionalCopyBase &
  operator=(const OptionalCopyBase &) = default;
  LIBC_INLINE constexpr OptionalCopyBase &
  operator=(OptionalCopyBase &&) = default;
};

template <typename U>
struct OptionalCopyBase<U, 0> : OptionalDestructorBase<U> {
  using OptionalDestructorBase<U>::OptionalDestructorBase;
  LIBC_INLINE constexpr OptionalCopyBase() = default;
  OptionalCopyBase(const OptionalCopyBase &) = delete;
  LIBC_INLINE constexpr OptionalCopyBase(OptionalCopyBase &&) = default;
  OptionalCopyBase &operator=(const OptionalCopyBase &) = delete;
  LIBC_INLINE constexpr OptionalCopyBase &
  operator=(OptionalCopyBase &&) = default;
};

template <typename U, int Kind = (is_trivially_destructible_v<U> &&
                                  is_trivially_move_constructible_v<U>)
                                     ? 2
                                 : is_move_constructible_v<U> ? 1
                                                              : 0>
struct OptionalMoveBase : OptionalCopyBase<U> {
  using OptionalCopyBase<U>::OptionalCopyBase;
};

template <typename U> struct OptionalMoveBase<U, 1> : OptionalCopyBase<U> {
  using OptionalCopyBase<U>::OptionalCopyBase;
  LIBC_INLINE constexpr OptionalMoveBase() = default;
  LIBC_INLINE constexpr OptionalMoveBase(const OptionalMoveBase &) = default;
  LIBC_INLINE constexpr OptionalMoveBase(OptionalMoveBase &&other) noexcept(
      is_nothrow_move_constructible_v<U>) {
    if (other.in_use) {
      construct_at(&this->stored_value, move(other.stored_value));
      this->in_use = true;
    }
  }
  LIBC_INLINE constexpr OptionalMoveBase &
  operator=(const OptionalMoveBase &) = default;
  LIBC_INLINE constexpr OptionalMoveBase &
  operator=(OptionalMoveBase &&) = default;
};

template <typename U> struct OptionalMoveBase<U, 0> : OptionalCopyBase<U> {
  using OptionalCopyBase<U>::OptionalCopyBase;
  LIBC_INLINE constexpr OptionalMoveBase() = default;
  LIBC_INLINE constexpr OptionalMoveBase(const OptionalMoveBase &) = default;
  OptionalMoveBase(OptionalMoveBase &&) = delete;
  LIBC_INLINE constexpr OptionalMoveBase &
  operator=(const OptionalMoveBase &) = default;
  OptionalMoveBase &operator=(OptionalMoveBase &&) = delete;
};

template <typename U,
          int Kind = (is_trivially_destructible_v<U> &&
                      is_trivially_copy_constructible_v<U> &&
                      is_trivially_copy_assignable_v<U>)
                         ? 2
                     : (is_copy_constructible_v<U> && is_copy_assignable_v<U>)
                         ? 1
                         : 0>
struct OptionalCopyAssignBase : OptionalMoveBase<U> {
  using OptionalMoveBase<U>::OptionalMoveBase;
};

template <typename U>
struct OptionalCopyAssignBase<U, 1> : OptionalMoveBase<U> {
  using OptionalMoveBase<U>::OptionalMoveBase;
  LIBC_INLINE constexpr OptionalCopyAssignBase() = default;
  LIBC_INLINE constexpr OptionalCopyAssignBase(const OptionalCopyAssignBase &) =
      default;
  LIBC_INLINE constexpr OptionalCopyAssignBase(OptionalCopyAssignBase &&) =
      default;
  LIBC_INLINE constexpr OptionalCopyAssignBase &
  operator=(const OptionalCopyAssignBase &other) {
    if (this != &other) {
      if (other.in_use) {
        if (this->in_use) {
          this->stored_value = other.stored_value;
        } else {
          construct_at(&this->stored_value, other.stored_value);
          this->in_use = true;
        }
      } else {
        this->reset();
      }
    }
    return *this;
  }
  LIBC_INLINE constexpr OptionalCopyAssignBase &
  operator=(OptionalCopyAssignBase &&) = default;
};

template <typename U>
struct OptionalCopyAssignBase<U, 0> : OptionalMoveBase<U> {
  using OptionalMoveBase<U>::OptionalMoveBase;
  LIBC_INLINE constexpr OptionalCopyAssignBase() = default;
  LIBC_INLINE constexpr OptionalCopyAssignBase(const OptionalCopyAssignBase &) =
      default;
  LIBC_INLINE constexpr OptionalCopyAssignBase(OptionalCopyAssignBase &&) =
      default;
  OptionalCopyAssignBase &operator=(const OptionalCopyAssignBase &) = delete;
  LIBC_INLINE constexpr OptionalCopyAssignBase &
  operator=(OptionalCopyAssignBase &&) = default;
};

template <typename U,
          int Kind = (is_trivially_destructible_v<U> &&
                      is_trivially_move_constructible_v<U> &&
                      is_trivially_move_assignable_v<U>)
                         ? 2
                     : (is_move_constructible_v<U> && is_move_assignable_v<U>)
                         ? 1
                         : 0>
struct OptionalStorage : OptionalCopyAssignBase<U> {
  using OptionalCopyAssignBase<U>::OptionalCopyAssignBase;
};

template <typename U> struct OptionalStorage<U, 1> : OptionalCopyAssignBase<U> {
  using OptionalCopyAssignBase<U>::OptionalCopyAssignBase;
  LIBC_INLINE constexpr OptionalStorage() = default;
  LIBC_INLINE constexpr OptionalStorage(const OptionalStorage &) = default;
  LIBC_INLINE constexpr OptionalStorage(OptionalStorage &&) = default;
  LIBC_INLINE constexpr OptionalStorage &
  operator=(const OptionalStorage &) = default;
  LIBC_INLINE constexpr OptionalStorage &operator=(
      OptionalStorage &&other) noexcept(is_nothrow_move_assignable_v<U> &&
                                        is_nothrow_move_constructible_v<U>) {
    if (this != &other) {
      if (other.in_use) {
        if (this->in_use) {
          this->stored_value = move(other.stored_value);
        } else {
          construct_at(&this->stored_value, move(other.stored_value));
          this->in_use = true;
        }
      } else {
        this->reset();
      }
    }
    return *this;
  }
};

template <typename U> struct OptionalStorage<U, 0> : OptionalCopyAssignBase<U> {
  using OptionalCopyAssignBase<U>::OptionalCopyAssignBase;
  LIBC_INLINE constexpr OptionalStorage() = default;
  LIBC_INLINE constexpr OptionalStorage(const OptionalStorage &) = default;
  LIBC_INLINE constexpr OptionalStorage(OptionalStorage &&) = default;
  LIBC_INLINE constexpr OptionalStorage &
  operator=(const OptionalStorage &) = default;
  OptionalStorage &operator=(OptionalStorage &&) = delete;
};

} // namespace optional_detail

template <typename T> class optional {
  optional_detail::OptionalStorage<T> storage;

public:
  using value_type = T;

  LIBC_INLINE constexpr optional() = default;
  LIBC_INLINE constexpr optional(nullopt_t) {}

  template <bool Dummy = true,
            enable_if_t<Dummy && is_copy_constructible_v<T>, int> = 0>
  LIBC_INLINE constexpr optional(const T &t) : storage(in_place, t) {}
  LIBC_INLINE constexpr optional(const optional &) = default;

  template <bool Dummy = true,
            enable_if_t<Dummy && is_move_constructible_v<T>, int> = 0>
  LIBC_INLINE constexpr optional(T &&t) : storage(in_place, move(t)) {}
  LIBC_INLINE constexpr optional(optional &&) = default;

  template <typename... ArgTypes>
  LIBC_INLINE constexpr optional(in_place_t, ArgTypes &&...Args)
      : storage(in_place, forward<ArgTypes>(Args)...) {}

  LIBC_INLINE constexpr optional &operator=(nullopt_t) {
    reset();
    return *this;
  }

  template <bool Dummy = true,
            enable_if_t<Dummy && is_move_constructible_v<T> &&
                            is_move_assignable_v<T>,
                        int> = 0>
  LIBC_INLINE constexpr optional &operator=(T &&t) {
    if (storage.in_use) {
      storage.stored_value = move(t);
    } else {
      construct_at(&storage.stored_value, move(t));
      storage.in_use = true;
    }
    return *this;
  }
  LIBC_INLINE constexpr optional &operator=(optional &&) = default;

  template <bool Dummy = true,
            enable_if_t<Dummy && is_copy_constructible_v<T> &&
                            is_copy_assignable_v<T>,
                        int> = 0>
  LIBC_INLINE constexpr optional &operator=(const T &t) {
    if (storage.in_use) {
      storage.stored_value = t;
    } else {
      construct_at(&storage.stored_value, t);
      storage.in_use = true;
    }
    return *this;
  }
  LIBC_INLINE constexpr optional &operator=(const optional &) = default;

  LIBC_INLINE constexpr void reset() { storage.reset(); }

  LIBC_INLINE constexpr const T &value() const & {
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
    return storage.stored_value;
  }

  LIBC_INLINE constexpr T &value() & {
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
    return storage.stored_value;
  }

  LIBC_INLINE constexpr explicit operator bool() const {
    return storage.in_use;
  }
  LIBC_INLINE constexpr bool has_value() const { return storage.in_use; }
  LIBC_INLINE constexpr const T *operator->() const {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
#endif
    return &storage.stored_value;
  }
  LIBC_INLINE constexpr T *operator->() {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
#endif
    return &storage.stored_value;
  }
  LIBC_INLINE constexpr const T &operator*() const & {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
#endif
    return storage.stored_value;
  }
  LIBC_INLINE constexpr T &operator*() & {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
#endif
    return storage.stored_value;
  }

  LIBC_INLINE constexpr T &&value() && {
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
    return move(storage.stored_value);
  }
  LIBC_INLINE constexpr T &&operator*() && {
#ifndef NDEBUG
    if (LIBC_UNLIKELY(!storage.in_use))
      __builtin_trap();
#endif
    return move(storage.stored_value);
  }

  template <typename U>
  LIBC_INLINE constexpr T value_or(U &&default_value) const & {
    return has_value() ? storage.stored_value
                       : static_cast<T>(forward<U>(default_value));
  }

  template <typename U> LIBC_INLINE constexpr T value_or(U &&default_value) && {
    return has_value() ? move(storage.stored_value)
                       : static_cast<T>(forward<U>(default_value));
  }

  template <typename... Args> LIBC_INLINE constexpr T &emplace(Args &&...args) {
    reset();
    cpp::construct_at(&storage.stored_value, forward<Args>(args)...);
    storage.in_use = true;
    return storage.stored_value;
  }
};

template <typename T> optional(T) -> optional<T>;

template <typename T>
LIBC_INLINE constexpr optional<decay_t<T>> make_optional(T &&v) {
  return optional<decay_t<T>>(forward<T>(v));
}

template <typename T, typename... Args>
LIBC_INLINE constexpr optional<T> make_optional(Args &&...args) {
  return optional<T>(in_place, forward<Args>(args)...);
}

template <typename T, typename U>
LIBC_INLINE constexpr bool operator==(const optional<T> &lhs,
                                      const optional<U> &rhs) {
  if (lhs.has_value() != rhs.has_value())
    return false;
  if (!lhs.has_value())
    return true;
  return *lhs == *rhs;
}

template <typename T, typename U>
LIBC_INLINE constexpr bool operator!=(const optional<T> &lhs,
                                      const optional<U> &rhs) {
  return !(lhs == rhs);
}

template <typename T>
LIBC_INLINE constexpr bool operator==(const optional<T> &opt, nullopt_t) {
  return !opt.has_value();
}

template <typename T>
LIBC_INLINE constexpr bool operator==(nullopt_t, const optional<T> &opt) {
  return !opt.has_value();
}

template <typename T>
LIBC_INLINE constexpr bool operator!=(const optional<T> &opt, nullopt_t) {
  return opt.has_value();
}

template <typename T>
LIBC_INLINE constexpr bool operator!=(nullopt_t, const optional<T> &opt) {
  return opt.has_value();
}

template <typename T, typename U,
          enable_if_t<!is_same_v<remove_cvref_t<U>, optional<T>> &&
                          !is_same_v<remove_cvref_t<U>, nullopt_t>,
                      int> = 0>
LIBC_INLINE constexpr bool operator==(const optional<T> &opt, const U &val) {
  return opt.has_value() ? (*opt == val) : false;
}

template <typename T, typename U,
          enable_if_t<!is_same_v<remove_cvref_t<U>, optional<T>> &&
                          !is_same_v<remove_cvref_t<U>, nullopt_t>,
                      int> = 0>
LIBC_INLINE constexpr bool operator==(const U &val, const optional<T> &opt) {
  return opt.has_value() ? (val == *opt) : false;
}

template <typename T, typename U,
          enable_if_t<!is_same_v<remove_cvref_t<U>, optional<T>> &&
                          !is_same_v<remove_cvref_t<U>, nullopt_t>,
                      int> = 0>
LIBC_INLINE constexpr bool operator!=(const optional<T> &opt, const U &val) {
  return !(opt == val);
}

template <typename T, typename U,
          enable_if_t<!is_same_v<remove_cvref_t<U>, optional<T>> &&
                          !is_same_v<remove_cvref_t<U>, nullopt_t>,
                      int> = 0>
LIBC_INLINE constexpr bool operator!=(const U &val, const optional<T> &opt) {
  return !(val == opt);
}

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_OPTIONAL_H
