//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Freestanding implementation of C++20 ranges, views, and range algorithms.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIBC_SRC___SUPPORT_CPP_RANGES_H
#define LLVM_LIBC_SRC___SUPPORT_CPP_RANGES_H

#include "hdr/types/size_t.h"
#include "src/__support/CPP/algorithm.h"
#include "src/__support/CPP/compare.h"
#include "src/__support/CPP/concepts.h"
#include "src/__support/CPP/functional.h"
#include "src/__support/CPP/initializer_list.h"
#include "src/__support/CPP/iterator.h"
#include "src/__support/CPP/optional.h"
#include "src/__support/CPP/span.h"
#include "src/__support/CPP/string_view.h"
#include "src/__support/CPP/tuple.h"
#include "src/__support/CPP/type_traits.h"
#include "src/__support/CPP/utility.h"
#include "src/__support/macros/attributes.h"
#include "src/__support/macros/config.h"

#include <stddef.h>

#if __cplusplus >= 202002L

namespace LIBC_NAMESPACE_DECL {
namespace cpp {
namespace ranges {

struct equal_to {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<T &&>(t) == static_cast<U &&>(u) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return static_cast<T &&>(t) == static_cast<U &&>(u);
  }
};

struct not_equal_to {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<T &&>(t) == static_cast<U &&>(u) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return !static_cast<bool>(static_cast<T &&>(t) == static_cast<U &&>(u));
  }
};

struct less {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<T &&>(t) < static_cast<U &&>(u) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return static_cast<T &&>(t) < static_cast<U &&>(u);
  }
};

struct greater {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<U &&>(u) < static_cast<T &&>(t) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return static_cast<U &&>(u) < static_cast<T &&>(t);
  }
};

struct less_equal {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<U &&>(u) < static_cast<T &&>(t) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return !static_cast<bool>(static_cast<U &&>(u) < static_cast<T &&>(t));
  }
};

struct greater_equal {
  using is_transparent = void;
  template <typename T, typename U>
    requires requires(T &&t, U &&u) {
      { static_cast<T &&>(t) < static_cast<U &&>(u) } -> convertible_to<bool>;
    }
  LIBC_INLINE constexpr bool operator()(T &&t, U &&u) const {
    return !static_cast<bool>(static_cast<T &&>(t) < static_cast<U &&>(u));
  }
};

template <class T> LIBC_INLINE_VAR constexpr bool enable_borrowed_range = false;

template <typename T, size_t Extent>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<span<T, Extent>> = true;

template <typename CharT, typename Traits>
LIBC_INLINE_VAR constexpr bool
    enable_borrowed_range<basic_string_view<CharT, Traits>> = true;

struct BeginFn {
  template <typename T, size_t N>
  LIBC_INLINE constexpr T *operator()(T (&arr)[N]) const noexcept {
    return arr;
  }
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            requires(T &&t) { t.begin(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.begin();
  }
};
LIBC_INLINE_VAR constexpr BeginFn begin{};

struct EndFn {
  template <typename T, size_t N>
  LIBC_INLINE constexpr T *operator()(T (&arr)[N]) const noexcept {
    return arr + N;
  }
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            requires(T &&t) { t.end(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.end();
  }
};
LIBC_INLINE_VAR constexpr EndFn end{};

struct CbeginFn {
  template <typename T>
    requires requires(const remove_reference_t<T> &t) { ranges::begin(t); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return ranges::begin(static_cast<const remove_reference_t<T> &>(t));
  }
};
LIBC_INLINE_VAR constexpr CbeginFn cbegin{};

struct CendFn {
  template <typename T>
    requires requires(const remove_reference_t<T> &t) { ranges::end(t); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return ranges::end(static_cast<const remove_reference_t<T> &>(t));
  }
};
LIBC_INLINE_VAR constexpr CendFn cend{};

struct RbeginFn {
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            requires(T &&t) { t.rbegin(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.rbegin();
  }
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            (!requires(T &&t) { t.rbegin(); }) && requires(T &&t) {
              { ranges::begin(t) } -> bidirectional_iterator;
              { ranges::end(t) } -> same_as<decltype(ranges::begin(t))>;
            }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return cpp::make_reverse_iterator(ranges::end(t));
  }
};
LIBC_INLINE_VAR constexpr RbeginFn rbegin{};

struct RendFn {
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            requires(T &&t) { t.rend(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.rend();
  }
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            (!requires(T &&t) { t.rend(); }) && requires(T &&t) {
              { ranges::begin(t) } -> bidirectional_iterator;
              { ranges::end(t) } -> same_as<decltype(ranges::begin(t))>;
            }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return cpp::make_reverse_iterator(ranges::begin(t));
  }
};
LIBC_INLINE_VAR constexpr RendFn rend{};

struct SizeFn {
  template <typename T, size_t N>
  LIBC_INLINE constexpr size_t operator()(const T (&)[N]) const noexcept {
    return N;
  }
  template <typename T>
    requires requires(T &&t) { t.size(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.size();
  }
  template <typename T>
    requires(!requires(T &&t) { t.size(); }) && requires(T &&t) {
      { ranges::begin(t) } -> random_access_iterator;
      ranges::end(t) - ranges::begin(t);
    }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return static_cast<size_t>(ranges::end(t) - ranges::begin(t));
  }
};
LIBC_INLINE_VAR constexpr SizeFn size{};

struct EmptyFn {
  template <typename T>
    requires requires(T &&t) { static_cast<bool>(t.empty()); }
  LIBC_INLINE constexpr bool operator()(T &&t) const {
    return static_cast<bool>(t.empty());
  }
  template <typename T>
    requires(!requires(T &&t) { t.empty(); }) &&
            requires(T &&t) { ranges::size(t) == 0; }
  LIBC_INLINE constexpr bool operator()(T &&t) const {
    return ranges::size(t) == 0;
  }
  template <typename T>
    requires(!requires(T &&t) { t.empty(); }) &&
            (!requires(T &&t) { ranges::size(t); }) &&
            requires(T &&t) { ranges::begin(t) == ranges::end(t); }
  LIBC_INLINE constexpr bool operator()(T &&t) const {
    return ranges::begin(t) == ranges::end(t);
  }
};
LIBC_INLINE_VAR constexpr EmptyFn empty{};

struct DataFn {
  template <typename T>
    requires(is_lvalue_reference_v<T> ||
             enable_borrowed_range<remove_cvref_t<T>>) &&
            requires(T &&t) { t.data(); }
  LIBC_INLINE constexpr auto operator()(T &&t) const {
    return t.data();
  }
  template <typename T, size_t N>
  LIBC_INLINE constexpr T *operator()(T (&arr)[N]) const noexcept {
    return arr;
  }
};
LIBC_INLINE_VAR constexpr DataFn data{};

template <typename T>
concept range = requires(T &t) {
  ranges::begin(t);
  ranges::end(t);
};

template <typename T>
concept borrowed_range = range<T> && (is_lvalue_reference_v<T> ||
                                      enable_borrowed_range<remove_cvref_t<T>>);

template <typename T>
concept sized_range = range<T> && requires(T &t) { ranges::size(t); };

template <typename R>
using iterator_t = decltype(ranges::begin(cpp::declval<R &>()));

template <typename R>
using sentinel_t = decltype(ranges::end(cpp::declval<R &>()));

template <typename R>
  requires range<R>
using range_difference_t = iter_difference_t<iterator_t<R>>;

template <typename R>
  requires range<R>
using range_value_t = iter_value_t<iterator_t<R>>;

template <typename R>
  requires range<R>
using range_reference_t = iter_reference_t<iterator_t<R>>;

template <typename T>
concept input_range = range<T> && input_iterator<iterator_t<T>>;

template <typename T>
concept forward_range = input_range<T> && forward_iterator<iterator_t<T>>;

template <typename T>
concept bidirectional_range =
    forward_range<T> && bidirectional_iterator<iterator_t<T>>;

template <typename T>
concept random_access_range =
    bidirectional_range<T> && random_access_iterator<iterator_t<T>>;

template <typename T>
concept contiguous_range = random_access_range<T> && requires(T &t) {
  { ranges::data(t) } -> same_as<add_pointer_t<range_reference_t<T>>>;
};

template <typename T>
concept common_range = range<T> && same_as<iterator_t<T>, sentinel_t<T>>;

struct view_base {};

template <typename Derived> class view_interface : public view_base {
  LIBC_INLINE constexpr Derived &derived() noexcept {
    return static_cast<Derived &>(*this);
  }
  LIBC_INLINE constexpr const Derived &derived() const noexcept {
    return static_cast<const Derived &>(*this);
  }

public:
  LIBC_INLINE constexpr bool empty()
    requires requires(Derived &d) { ranges::begin(d) == ranges::end(d); }
  {
    return ranges::begin(derived()) == ranges::end(derived());
  }

  LIBC_INLINE constexpr bool empty() const
    requires requires(const Derived &d) { ranges::begin(d) == ranges::end(d); }
  {
    return ranges::begin(derived()) == ranges::end(derived());
  }

  LIBC_INLINE constexpr explicit operator bool()
    requires requires(Derived &d) { ranges::empty(d); }
  {
    return !ranges::empty(derived());
  }

  LIBC_INLINE constexpr explicit operator bool() const
    requires requires(const Derived &d) { ranges::empty(d); }
  {
    return !ranges::empty(derived());
  }

  LIBC_INLINE constexpr auto data()
    requires requires(Derived &d) {
      ranges::begin(d);
      requires is_pointer_v<decltype(ranges::begin(d))>;
    }
  {
    return ranges::begin(derived());
  }

  LIBC_INLINE constexpr auto data() const
    requires requires(const Derived &d) {
      ranges::begin(d);
      requires is_pointer_v<decltype(ranges::begin(d))>;
    }
  {
    return ranges::begin(derived());
  }

  LIBC_INLINE constexpr auto size()
    requires requires(Derived &d) { ranges::end(d) - ranges::begin(d); }
  {
    return static_cast<size_t>(ranges::end(derived()) -
                               ranges::begin(derived()));
  }

  LIBC_INLINE constexpr auto size() const
    requires requires(const Derived &d) { ranges::end(d) - ranges::begin(d); }
  {
    return static_cast<size_t>(ranges::end(derived()) -
                               ranges::begin(derived()));
  }

  LIBC_INLINE constexpr decltype(auto) front()
    requires forward_range<Derived>
  {
    return *ranges::begin(derived());
  }

  LIBC_INLINE constexpr decltype(auto) front() const
    requires forward_range<const Derived>
  {
    return *ranges::begin(derived());
  }

  LIBC_INLINE constexpr decltype(auto) back()
    requires bidirectional_range<Derived> && common_range<Derived>
  {
    auto it = ranges::end(derived());
    --it;
    return *it;
  }

  LIBC_INLINE constexpr decltype(auto) back() const
    requires bidirectional_range<const Derived> && common_range<const Derived>
  {
    auto it = ranges::end(derived());
    --it;
    return *it;
  }

  template <typename R = Derived>
    requires random_access_range<R>
  LIBC_INLINE constexpr decltype(auto) operator[](range_difference_t<R> n) {
    return ranges::begin(derived())[n];
  }

  template <typename R = const Derived>
    requires random_access_range<R>
  LIBC_INLINE constexpr decltype(auto)
  operator[](range_difference_t<R> n) const {
    return ranges::begin(derived())[n];
  }
};

namespace ranges_detail {
template <typename T> struct is_initializer_list : false_type {};
template <typename E>
struct is_initializer_list<initializer_list<E>> : true_type {};

template <typename T> struct is_view_interface : false_type {};
template <typename D>
struct is_view_interface<view_interface<D>> : true_type {};

template <typename T>
LIBC_INLINE constexpr bool
derived_from_view_interface_impl(const view_interface<T> *) {
  return true;
}
LIBC_INLINE constexpr bool derived_from_view_interface_impl(...) {
  return false;
}
} // namespace ranges_detail

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_view =
    derived_from<T, view_base> ||
    ranges_detail::derived_from_view_interface_impl(static_cast<T *>(nullptr));

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_view<span<T, dynamic_extent>> = true;
template <typename T, size_t N>
LIBC_INLINE_VAR constexpr bool enable_view<span<T, N>> = true;
template <typename CharT, typename Traits>
LIBC_INLINE_VAR constexpr bool enable_view<basic_string_view<CharT, Traits>> =
    true;

template <typename T>
concept view = range<T> && movable<T> && enable_view<T>;

template <typename T>
concept viewable_range =
    range<T> &&
    ((view<remove_cvref_t<T>> && constructible_from<remove_cvref_t<T>, T>) ||
     (!view<remove_cvref_t<T>> &&
      (is_lvalue_reference_v<T> ||
       (movable<remove_reference_t<T>> &&
        !ranges_detail::is_initializer_list<remove_cvref_t<T>>::value))));

namespace ranges_detail {

template <typename Derived> struct RangeAdaptorClosure {
  template <typename R>
    requires viewable_range<R> &&
             requires(R &&r, const Derived &d) { d(cpp::forward<R>(r)); }
  LIBC_INLINE friend constexpr auto operator|(R &&r, const Derived &d) {
    return d(cpp::forward<R>(r));
  }
};

template <typename Fn> class CopyableBox {
  optional<Fn> val;

public:
  LIBC_INLINE constexpr CopyableBox()
    requires default_initializable<Fn>
      : val(in_place) {}

  LIBC_INLINE constexpr explicit CopyableBox(const Fn &f) : val(f) {}
  LIBC_INLINE constexpr explicit CopyableBox(Fn &&f) : val(cpp::move(f)) {}

  LIBC_INLINE constexpr CopyableBox(const CopyableBox &) = default;
  LIBC_INLINE constexpr CopyableBox(CopyableBox &&) = default;

  LIBC_INLINE constexpr CopyableBox &operator=(const CopyableBox &other) {
    if (this != &other) {
      if constexpr (copyable<Fn>) {
        val = other.val;
      } else {
        if (other.val.has_value())
          val.emplace(*other.val);
        else
          val.reset();
      }
    }
    return *this;
  }

  LIBC_INLINE constexpr CopyableBox &operator=(CopyableBox &&other) {
    if (this != &other) {
      if constexpr (movable<Fn>) {
        val = cpp::move(other.val);
      } else {
        if (other.val.has_value())
          val.emplace(cpp::move(*other.val));
        else
          val.reset();
      }
    }
    return *this;
  }

  LIBC_INLINE constexpr Fn &operator*() & { return *val; }
  LIBC_INLINE constexpr const Fn &operator*() const & { return *val; }
};

} // namespace ranges_detail

template <range R>
  requires is_object_v<R>
class ref_view : public view_interface<ref_view<R>> {
  R *r_ = nullptr;

  static void fun(R &);
  static void fun(R &&) = delete;

public:
  template <typename T>
    requires(!same_as<remove_cvref_t<T>, ref_view>) && convertible_to<T, R &> &&
            requires { fun(cpp::declval<T>()); }
  LIBC_INLINE constexpr ref_view(T &&t)
      : r_(__builtin_addressof(static_cast<R &>(cpp::forward<T>(t)))) {}

  LIBC_INLINE constexpr R &base() const { return *r_; }
  LIBC_INLINE constexpr iterator_t<R> begin() const {
    return ranges::begin(*r_);
  }
  LIBC_INLINE constexpr sentinel_t<R> end() const { return ranges::end(*r_); }

  LIBC_INLINE constexpr bool empty() const
    requires requires { ranges::empty(*r_); }
  {
    return ranges::empty(*r_);
  }

  LIBC_INLINE constexpr auto size() const
    requires sized_range<R>
  {
    return ranges::size(*r_);
  }

  LIBC_INLINE constexpr auto data() const
    requires contiguous_range<R>
  {
    return ranges::data(*r_);
  }
};

template <typename R> ref_view(R &) -> ref_view<R>;

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<ref_view<T>> = true;

template <range R>
  requires movable<R>
class owning_view : public view_interface<owning_view<R>> {
  R r_ = R();

public:
  LIBC_INLINE constexpr owning_view()
    requires default_initializable<R>
  = default;

  LIBC_INLINE constexpr owning_view(R &&t) : r_(cpp::move(t)) {}

  LIBC_INLINE constexpr owning_view(owning_view &&) = default;
  LIBC_INLINE constexpr owning_view &operator=(owning_view &&) = default;

  LIBC_INLINE constexpr R &base() & noexcept { return r_; }
  LIBC_INLINE constexpr const R &base() const & noexcept { return r_; }
  LIBC_INLINE constexpr R &&base() && noexcept { return cpp::move(r_); }

  LIBC_INLINE constexpr iterator_t<R> begin() { return ranges::begin(r_); }
  LIBC_INLINE constexpr auto begin() const
    requires range<const R>
  {
    return ranges::begin(r_);
  }

  LIBC_INLINE constexpr sentinel_t<R> end() { return ranges::end(r_); }
  LIBC_INLINE constexpr auto end() const
    requires range<const R>
  {
    return ranges::end(r_);
  }

  LIBC_INLINE constexpr bool empty()
    requires requires { ranges::empty(r_); }
  {
    return ranges::empty(r_);
  }
  LIBC_INLINE constexpr bool empty() const
    requires requires { ranges::empty(r_); }
  {
    return ranges::empty(r_);
  }

  LIBC_INLINE constexpr auto size()
    requires sized_range<R>
  {
    return ranges::size(r_);
  }
  LIBC_INLINE constexpr auto size() const
    requires sized_range<const R>
  {
    return ranges::size(r_);
  }

  LIBC_INLINE constexpr auto data()
    requires contiguous_range<R>
  {
    return ranges::data(r_);
  }
  LIBC_INLINE constexpr auto data() const
    requires contiguous_range<const R>
  {
    return ranges::data(r_);
  }
};

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<owning_view<T>> =
    enable_borrowed_range<T>;

enum class subrange_kind : bool { unsized, sized };

template <input_or_output_iterator I, sentinel_for<I> S = I,
          subrange_kind K = random_access_iterator<I> && same_as<I, S>
                                ? subrange_kind::sized
                                : subrange_kind::unsized>
class subrange : public view_interface<subrange<I, S, K>> {
  I begin_{};
  S end_{};

public:
  LIBC_INLINE constexpr subrange()
    requires default_initializable<I>
  = default;

  LIBC_INLINE constexpr subrange(I i, S s) : begin_(cpp::move(i)), end_(s) {}

  LIBC_INLINE constexpr subrange(I i, S s, size_t)
      : begin_(cpp::move(i)), end_(s) {}

  template <typename R>
    requires(!same_as<remove_cvref_t<R>, subrange>) && borrowed_range<R> &&
                convertible_to<iterator_t<R>, I> &&
                convertible_to<sentinel_t<R>, S>
  LIBC_INLINE constexpr subrange(R &&r)
      : begin_(ranges::begin(r)), end_(ranges::end(r)) {}

  template <typename R>
    requires borrowed_range<R> && convertible_to<iterator_t<R>, I> &&
                 convertible_to<sentinel_t<R>, S>
  LIBC_INLINE constexpr subrange(R &&r, size_t)
      : begin_(ranges::begin(r)), end_(ranges::end(r)) {}

  LIBC_INLINE constexpr I begin() const
    requires copyable<I>
  {
    return begin_;
  }
  [[nodiscard]] LIBC_INLINE constexpr I begin()
    requires(!copyable<I>)
  {
    return cpp::move(begin_);
  }

  LIBC_INLINE constexpr S end() const { return end_; }
  LIBC_INLINE constexpr bool empty() const { return begin_ == end_; }

  LIBC_INLINE constexpr size_t size() const
    requires(K == subrange_kind::sized)
  {
    return static_cast<size_t>(end_ - begin_);
  }

  [[nodiscard]] LIBC_INLINE constexpr subrange
  next(iter_difference_t<I> n = 1) const &
    requires forward_iterator<I>
  {
    auto tmp = *this;
    tmp.advance(n);
    return tmp;
  }

  [[nodiscard]] LIBC_INLINE constexpr subrange
  next(iter_difference_t<I> n = 1) && {
    advance(n);
    return cpp::move(*this);
  }

  [[nodiscard]] LIBC_INLINE constexpr subrange
  prev(iter_difference_t<I> n = 1) const
    requires bidirectional_iterator<I>
  {
    auto tmp = *this;
    tmp.advance(-n);
    return tmp;
  }

  LIBC_INLINE constexpr subrange &advance(iter_difference_t<I> n) {
    cpp::advance(begin_, n);
    return *this;
  }
};

template <input_or_output_iterator I, sentinel_for<I> S>
subrange(I, S) -> subrange<I, S>;

template <input_or_output_iterator I, sentinel_for<I> S>
subrange(I, S, size_t) -> subrange<I, S, subrange_kind::sized>;

template <borrowed_range R>
subrange(R &&)
    -> subrange<iterator_t<R>, sentinel_t<R>,
                sized_range<R> ? subrange_kind::sized : subrange_kind::unsized>;

template <typename I, typename S, subrange_kind K>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<subrange<I, S, K>> = true;

template <size_t N, class I, class S, subrange_kind K>
  requires(N < 2)
LIBC_INLINE constexpr auto get(const subrange<I, S, K> &r) {
  if constexpr (N == 0)
    return r.begin();
  else
    return r.end();
}

template <typename T>
  requires is_object_v<T>
class empty_view : public view_interface<empty_view<T>> {
public:
  LIBC_INLINE static constexpr T *begin() noexcept { return nullptr; }
  LIBC_INLINE static constexpr T *end() noexcept { return nullptr; }
  LIBC_INLINE static constexpr T *data() noexcept { return nullptr; }
  LIBC_INLINE static constexpr size_t size() noexcept { return 0; }
  LIBC_INLINE static constexpr bool empty() noexcept { return true; }
};

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<empty_view<T>> = true;

template <typename T>
  requires move_constructible<T> && is_object_v<T>
class single_view : public view_interface<single_view<T>> {
  ranges_detail::CopyableBox<T> val_;

public:
  LIBC_INLINE constexpr single_view()
    requires default_initializable<T>
  = default;
  LIBC_INLINE constexpr explicit single_view(const T &t) : val_(t) {}
  LIBC_INLINE constexpr explicit single_view(T &&t) : val_(cpp::move(t)) {}

  LIBC_INLINE constexpr T *begin() noexcept { return data(); }
  LIBC_INLINE constexpr const T *begin() const noexcept { return data(); }
  LIBC_INLINE constexpr T *end() noexcept { return data() + 1; }
  LIBC_INLINE constexpr const T *end() const noexcept { return data() + 1; }
  LIBC_INLINE static constexpr size_t size() noexcept { return 1; }
  LIBC_INLINE constexpr T *data() noexcept {
    return __builtin_addressof(*val_);
  }
  LIBC_INLINE constexpr const T *data() const noexcept {
    return __builtin_addressof(*val_);
  }
};

struct UnreachableSentinel {
  template <typename I>
  LIBC_INLINE friend constexpr bool operator==(const I &,
                                               UnreachableSentinel) noexcept {
    return false;
  }
};

template <typename W, typename Bound = UnreachableSentinel>
class iota_view : public view_interface<iota_view<W, Bound>> {
  W value_{};
  Bound bound_{};

public:
  struct Iterator {
    using value_type = W;
    using difference_type = ptrdiff_t;
    using reference = W;
    using pointer = void;
    using iterator_category = random_access_iterator_tag;

    W current{};

    LIBC_INLINE constexpr Iterator() = default;
    LIBC_INLINE constexpr explicit Iterator(W v) : current(v) {}

    LIBC_INLINE constexpr W operator*() const { return current; }
    LIBC_INLINE constexpr Iterator &operator++() {
      ++current;
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator++(int) {
      auto tmp = *this;
      ++current;
      return tmp;
    }
    LIBC_INLINE constexpr Iterator &operator--() {
      --current;
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator--(int) {
      auto tmp = *this;
      --current;
      return tmp;
    }
    LIBC_INLINE constexpr Iterator &operator+=(difference_type n) {
      current = static_cast<W>(current + n);
      return *this;
    }
    LIBC_INLINE constexpr Iterator &operator-=(difference_type n) {
      current = static_cast<W>(current - n);
      return *this;
    }
    LIBC_INLINE constexpr W operator[](difference_type n) const {
      return static_cast<W>(current + n);
    }

    LIBC_INLINE friend constexpr Iterator operator+(Iterator i,
                                                    difference_type n) {
      i += n;
      return i;
    }
    LIBC_INLINE friend constexpr Iterator operator+(difference_type n,
                                                    Iterator i) {
      i += n;
      return i;
    }
    LIBC_INLINE friend constexpr Iterator operator-(Iterator i,
                                                    difference_type n) {
      i -= n;
      return i;
    }
    LIBC_INLINE friend constexpr difference_type operator-(const Iterator &a,
                                                           const Iterator &b) {
      return static_cast<difference_type>(a.current) -
             static_cast<difference_type>(b.current);
    }

    LIBC_INLINE friend constexpr bool operator==(const Iterator &a,
                                                 const Iterator &b) = default;
    LIBC_INLINE friend constexpr auto operator<=>(const Iterator &a,
                                                  const Iterator &b) = default;
    LIBC_INLINE friend constexpr bool operator==(const Iterator &a,
                                                 const Bound &b)
      requires(!same_as<Bound, UnreachableSentinel>)
    {
      return a.current == b;
    }
  };

  LIBC_INLINE constexpr iota_view() = default;
  LIBC_INLINE constexpr explicit iota_view(W value) : value_(value) {}
  LIBC_INLINE constexpr iota_view(W value, Bound bound)
      : value_(value), bound_(bound) {}

  LIBC_INLINE constexpr Iterator begin() const { return Iterator(value_); }
  LIBC_INLINE constexpr auto end() const {
    if constexpr (same_as<Bound, W>)
      return Iterator(bound_);
    else
      return bound_;
  }
  LIBC_INLINE constexpr size_t size() const
    requires(!same_as<Bound, UnreachableSentinel>)
  {
    return static_cast<size_t>(bound_ - value_);
  }
};

template <typename W, typename Bound>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<iota_view<W, Bound>> =
    true;

namespace views {

struct AllFn : ranges::ranges_detail::RangeAdaptorClosure<AllFn> {
  template <typename R>
    requires ranges::viewable_range<R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    if constexpr (ranges::view<remove_cvref_t<R>>)
      return cpp::forward<R>(r);
    else if constexpr (is_lvalue_reference_v<R>)
      return ranges::ref_view{cpp::forward<R>(r)};
    else
      return ranges::owning_view<remove_cvref_t<R>>{cpp::forward<R>(r)};
  }
};
LIBC_INLINE_VAR constexpr AllFn all{};

template <ranges::viewable_range R>
using all_t = decltype(all(cpp::declval<R>()));

} // namespace views

template <view V>
  requires bidirectional_range<V> && common_range<V>
class reverse_view : public view_interface<reverse_view<V>> {
  V base_{};

public:
  LIBC_INLINE constexpr reverse_view()
    requires default_initializable<V>
  = default;
  LIBC_INLINE constexpr explicit reverse_view(V r) : base_(cpp::move(r)) {}

  LIBC_INLINE constexpr V base() const &
    requires copy_constructible<V>
  {
    return base_;
  }
  LIBC_INLINE constexpr V base() && { return cpp::move(base_); }

  LIBC_INLINE constexpr reverse_iterator<iterator_t<V>> begin() {
    return cpp::make_reverse_iterator(ranges::end(base_));
  }
  LIBC_INLINE constexpr auto begin() const
    requires bidirectional_range<const V> && common_range<const V>
  {
    return cpp::make_reverse_iterator(ranges::end(base_));
  }

  LIBC_INLINE constexpr reverse_iterator<iterator_t<V>> end() {
    return cpp::make_reverse_iterator(ranges::begin(base_));
  }
  LIBC_INLINE constexpr auto end() const
    requires bidirectional_range<const V> && common_range<const V>
  {
    return cpp::make_reverse_iterator(ranges::begin(base_));
  }

  LIBC_INLINE constexpr auto size()
    requires sized_range<V>
  {
    return ranges::size(base_);
  }
  LIBC_INLINE constexpr auto size() const
    requires sized_range<const V>
  {
    return ranges::size(base_);
  }
};

template <typename R> reverse_view(R &&) -> reverse_view<views::all_t<R>>;

template <typename T>
LIBC_INLINE_VAR constexpr bool enable_borrowed_range<reverse_view<T>> =
    enable_borrowed_range<T>;

template <input_range V, move_constructible F>
  requires view<V> && is_object_v<F> &&
           regular_invocable<F &, range_reference_t<V>>
class transform_view : public view_interface<transform_view<V, F>> {
  V base_{};
  ranges_detail::CopyableBox<F> fun_;

  template <bool Const> class Iterator {
    using Parent = conditional_t<Const, const transform_view, transform_view>;
    using Base = conditional_t<Const, const V, V>;

    iterator_t<Base> current_{};
    Parent *parent_ = nullptr;

  public:
    using difference_type = range_difference_t<Base>;
    using reference = invoke_result_t<conditional_t<Const, const F &, F &>,
                                      range_reference_t<Base>>;
    using value_type = remove_cvref_t<reference>;
    using pointer = void;
    using iterator_category = conditional_t<
        random_access_range<Base>, random_access_iterator_tag,
        conditional_t<bidirectional_range<Base>, bidirectional_iterator_tag,
                      conditional_t<forward_range<Base>, forward_iterator_tag,
                                    input_iterator_tag>>>;

    LIBC_INLINE constexpr Iterator() = default;
    LIBC_INLINE constexpr Iterator(Parent &parent, iterator_t<Base> current)
        : current_(cpp::move(current)), parent_(&parent) {}

    LIBC_INLINE constexpr const iterator_t<Base> &base() const & noexcept {
      return current_;
    }
    LIBC_INLINE constexpr iterator_t<Base> base() && {
      return cpp::move(current_);
    }

    LIBC_INLINE constexpr decltype(auto) operator*() const {
      return cpp::invoke(*parent_->fun_, *current_);
    }

    LIBC_INLINE constexpr Iterator &operator++() {
      ++current_;
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator++(int) {
      auto tmp = *this;
      ++current_;
      return tmp;
    }

    LIBC_INLINE constexpr Iterator &operator--()
      requires bidirectional_range<Base>
    {
      --current_;
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator--(int)
      requires bidirectional_range<Base>
    {
      auto tmp = *this;
      --current_;
      return tmp;
    }

    LIBC_INLINE constexpr Iterator &operator+=(difference_type n)
      requires random_access_range<Base>
    {
      current_ += n;
      return *this;
    }
    LIBC_INLINE constexpr Iterator &operator-=(difference_type n)
      requires random_access_range<Base>
    {
      current_ -= n;
      return *this;
    }
    LIBC_INLINE constexpr decltype(auto) operator[](difference_type n) const
      requires random_access_range<Base>
    {
      return cpp::invoke(*parent_->fun_, current_[n]);
    }

    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const Iterator &y) {
      return x.current_ == y.current_;
    }
    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const sentinel_t<Base> &s)
      requires(!same_as<iterator_t<Base>, sentinel_t<Base>>)
    {
      return x.current_ == s;
    }

    LIBC_INLINE friend constexpr bool operator<(const Iterator &x,
                                                const Iterator &y)
      requires random_access_range<Base>
    {
      return x.current_ < y.current_;
    }
    LIBC_INLINE friend constexpr bool operator>(const Iterator &x,
                                                const Iterator &y)
      requires random_access_range<Base>
    {
      return y < x;
    }
    LIBC_INLINE friend constexpr bool operator<=(const Iterator &x,
                                                 const Iterator &y)
      requires random_access_range<Base>
    {
      return !(y < x);
    }
    LIBC_INLINE friend constexpr bool operator>=(const Iterator &x,
                                                 const Iterator &y)
      requires random_access_range<Base>
    {
      return !(x < y);
    }

    LIBC_INLINE friend constexpr Iterator operator+(Iterator i,
                                                    difference_type n)
      requires random_access_range<Base>
    {
      return Iterator(*i.parent_, i.current_ + n);
    }
    LIBC_INLINE friend constexpr Iterator operator+(difference_type n,
                                                    Iterator i)
      requires random_access_range<Base>
    {
      return Iterator(*i.parent_, i.current_ + n);
    }
    LIBC_INLINE friend constexpr Iterator operator-(Iterator i,
                                                    difference_type n)
      requires random_access_range<Base>
    {
      return Iterator(*i.parent_, i.current_ - n);
    }
    LIBC_INLINE friend constexpr difference_type operator-(const Iterator &x,
                                                           const Iterator &y)
      requires random_access_range<Base>
    {
      return x.current_ - y.current_;
    }
  };

public:
  LIBC_INLINE constexpr transform_view()
    requires default_initializable<V> && default_initializable<F>
  = default;

  LIBC_INLINE constexpr transform_view(V base, F fun)
      : base_(cpp::move(base)), fun_(cpp::move(fun)) {}

  LIBC_INLINE constexpr Iterator<false> begin() {
    return Iterator<false>(*this, ranges::begin(base_));
  }
  LIBC_INLINE constexpr Iterator<true> begin() const
    requires range<const V> &&
             regular_invocable<const F &, range_reference_t<const V>>
  {
    return Iterator<true>(*this, ranges::begin(base_));
  }

  LIBC_INLINE constexpr auto end() {
    if constexpr (common_range<V>)
      return Iterator<false>(*this, ranges::end(base_));
    else
      return ranges::end(base_);
  }
  LIBC_INLINE constexpr auto end() const
    requires range<const V> &&
             regular_invocable<const F &, range_reference_t<const V>>
  {
    if constexpr (common_range<const V>)
      return Iterator<true>(*this, ranges::end(base_));
    else
      return ranges::end(base_);
  }

  LIBC_INLINE constexpr auto size()
    requires sized_range<V>
  {
    return ranges::size(base_);
  }
  LIBC_INLINE constexpr auto size() const
    requires sized_range<const V>
  {
    return ranges::size(base_);
  }
};

template <typename R, typename F>
transform_view(R &&, F) -> transform_view<views::all_t<R>, F>;

template <input_range V, typename Pred>
  requires view<V> && is_object_v<Pred> &&
           predicate<Pred &, range_reference_t<V>>
class filter_view : public view_interface<filter_view<V, Pred>> {
  V base_{};
  ranges_detail::CopyableBox<Pred> pred_;

public:
  class Iterator {
    iterator_t<V> current_{};
    filter_view *parent_ = nullptr;

    LIBC_INLINE constexpr void satisfy() {
      auto last = ranges::end(parent_->base_);
      while (current_ != last && !cpp::invoke(*parent_->pred_, *current_))
        ++current_;
    }

  public:
    using difference_type = range_difference_t<V>;
    using value_type = range_value_t<V>;
    using reference = range_reference_t<V>;
    using pointer = void;
    using iterator_category =
        conditional_t<bidirectional_range<V>, bidirectional_iterator_tag,
                      conditional_t<forward_range<V>, forward_iterator_tag,
                                    input_iterator_tag>>;

    LIBC_INLINE constexpr Iterator() = default;
    LIBC_INLINE constexpr Iterator(filter_view &parent, iterator_t<V> current,
                                   bool find_first)
        : current_(cpp::move(current)), parent_(&parent) {
      if (find_first)
        satisfy();
    }

    LIBC_INLINE constexpr decltype(auto) operator*() const { return *current_; }

    LIBC_INLINE constexpr Iterator &operator++() {
      ++current_;
      satisfy();
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator++(int) {
      auto tmp = *this;
      ++*this;
      return tmp;
    }

    LIBC_INLINE constexpr Iterator &operator--()
      requires bidirectional_range<V>
    {
      do {
        --current_;
      } while (!cpp::invoke(*parent_->pred_, *current_));
      return *this;
    }
    LIBC_INLINE constexpr Iterator operator--(int)
      requires bidirectional_range<V>
    {
      auto tmp = *this;
      --*this;
      return tmp;
    }

    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const Iterator &y) {
      return x.current_ == y.current_;
    }
    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const sentinel_t<V> &s)
      requires(!same_as<iterator_t<V>, sentinel_t<V>>)
    {
      return x.current_ == s;
    }
  };

  LIBC_INLINE constexpr filter_view()
    requires default_initializable<V> && default_initializable<Pred>
  = default;

  LIBC_INLINE constexpr filter_view(V base, Pred pred)
      : base_(cpp::move(base)), pred_(cpp::move(pred)) {}

  LIBC_INLINE constexpr Iterator begin() {
    return Iterator(*this, ranges::begin(base_), true);
  }
  LIBC_INLINE constexpr auto end() {
    if constexpr (common_range<V>)
      return Iterator(*this, ranges::end(base_), false);
    else
      return ranges::end(base_);
  }
};

template <typename R, typename Pred>
filter_view(R &&, Pred) -> filter_view<views::all_t<R>, Pred>;

template <input_range V>
  requires view<V> && input_range<range_reference_t<V>>
class join_view : public view_interface<join_view<V>> {
  V base_{};

  template <bool Const> class Iterator {
    using Parent = conditional_t<Const, const join_view, join_view>;
    using Base = conditional_t<Const, const V, V>;
    using InnerRef = range_reference_t<Base>;
    using InnerVal = remove_cvref_t<InnerRef>;
    LIBC_INLINE_VAR static constexpr bool REF_IS_GLVALUE =
        is_reference_v<InnerRef>;
    using InnerIter =
        iterator_t<conditional_t<REF_IS_GLVALUE, InnerRef, InnerVal &>>;
    using InnerSent =
        sentinel_t<conditional_t<REF_IS_GLVALUE, InnerRef, InnerVal &>>;

    iterator_t<Base> outer_{};
    InnerIter inner_{};
    InnerSent inner_end_{};
    Parent *parent_ = nullptr;
    optional<conditional_t<REF_IS_GLVALUE, char, InnerVal>> cache_{};

    LIBC_INLINE constexpr void satisfy() {
      auto outer_end = ranges::end(parent_->base_);
      while (outer_ != outer_end) {
        if constexpr (REF_IS_GLVALUE) {
          auto &&rng = *outer_;
          inner_ = ranges::begin(rng);
          inner_end_ = ranges::end(rng);
        } else {
          cache_.emplace(*outer_);
          inner_ = ranges::begin(*cache_);
          inner_end_ = ranges::end(*cache_);
        }
        if (inner_ != inner_end_)
          return;
        ++outer_;
      }
      inner_ = InnerIter{};
      inner_end_ = InnerSent{};
    }

  public:
    using difference_type = ptrdiff_t;
    using value_type = iter_value_t<InnerIter>;
    using reference = iter_reference_t<InnerIter>;
    using pointer = void;
    using iterator_category =
        conditional_t<forward_range<Base> && forward_iterator<InnerIter> &&
                          (REF_IS_GLVALUE || copyable<InnerVal>),
                      forward_iterator_tag, input_iterator_tag>;

    LIBC_INLINE constexpr Iterator() = default;
    LIBC_INLINE constexpr Iterator(Parent &parent, iterator_t<Base> outer,
                                   bool at_end)
        : outer_(cpp::move(outer)), parent_(&parent) {
      if (!at_end)
        satisfy();
    }

    LIBC_INLINE constexpr decltype(auto) operator*() const { return *inner_; }

    LIBC_INLINE constexpr Iterator &operator++() {
      ++inner_;
      if (inner_ == inner_end_) {
        ++outer_;
        satisfy();
      }
      return *this;
    }

    LIBC_INLINE constexpr Iterator operator++(int) {
      auto tmp = *this;
      ++*this;
      return tmp;
    }

    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const Iterator &y) {
      if (x.outer_ != y.outer_)
        return false;
      if (x.parent_ == nullptr || x.outer_ == ranges::end(x.parent_->base_))
        return true;
      return x.inner_ == y.inner_;
    }

    LIBC_INLINE friend constexpr bool operator==(const Iterator &x,
                                                 const sentinel_t<Base> &s)
      requires(!same_as<iterator_t<Base>, sentinel_t<Base>>)
    {
      return x.outer_ == s;
    }
  };

public:
  LIBC_INLINE constexpr join_view()
    requires default_initializable<V>
  = default;

  LIBC_INLINE constexpr explicit join_view(V base) : base_(cpp::move(base)) {}

  LIBC_INLINE constexpr auto begin() {
    return Iterator<false>(*this, ranges::begin(base_),
                           ranges::begin(base_) == ranges::end(base_));
  }
  LIBC_INLINE constexpr auto begin() const
    requires input_range<const V> &&
             (is_reference_v<range_reference_t<const V>> ||
              move_constructible<remove_cvref_t<range_reference_t<const V>>>)
  {
    return Iterator<true>(*this, ranges::begin(base_),
                          ranges::begin(base_) == ranges::end(base_));
  }

  LIBC_INLINE constexpr auto end() {
    if constexpr (common_range<V>)
      return Iterator<false>(*this, ranges::end(base_), true);
    else
      return ranges::end(base_);
  }
  LIBC_INLINE constexpr auto end() const
    requires input_range<const V> &&
             (is_reference_v<range_reference_t<const V>> ||
              move_constructible<remove_cvref_t<range_reference_t<const V>>>)
  {
    if constexpr (common_range<const V>)
      return Iterator<true>(*this, ranges::end(base_), true);
    else
      return ranges::end(base_);
  }
};

template <typename R> join_view(R &&) -> join_view<views::all_t<R>>;

namespace views {

template <typename T> LIBC_INLINE_VAR constexpr ranges::empty_view<T> empty{};

struct SingleFn {
  template <typename T> LIBC_INLINE constexpr auto operator()(T &&t) const {
    return ranges::single_view<decay_t<T>>(cpp::forward<T>(t));
  }
};
LIBC_INLINE_VAR constexpr SingleFn single{};

struct IotaFn {
  template <typename W> LIBC_INLINE constexpr auto operator()(W value) const {
    return ranges::iota_view<W>(value);
  }
  template <typename W, typename Bound>
  LIBC_INLINE constexpr auto operator()(W value, Bound bound) const {
    return ranges::iota_view<W, Bound>(value, bound);
  }
};
LIBC_INLINE_VAR constexpr IotaFn iota{};

struct ReverseFn : ranges::ranges_detail::RangeAdaptorClosure<ReverseFn> {
  template <ranges::viewable_range R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    return ranges::reverse_view(all(cpp::forward<R>(r)));
  }
};
LIBC_INLINE_VAR constexpr ReverseFn reverse{};

template <typename F>
struct TransformClosure
    : ranges::ranges_detail::RangeAdaptorClosure<TransformClosure<F>> {
  F fun;
  template <ranges::viewable_range R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    return ranges::transform_view(all(cpp::forward<R>(r)), fun);
  }
};

struct TransformFn {
  template <ranges::viewable_range R, typename F>
  LIBC_INLINE constexpr auto operator()(R &&r, F &&f) const {
    return ranges::transform_view(all(cpp::forward<R>(r)), cpp::forward<F>(f));
  }
  template <typename F>
  LIBC_INLINE constexpr TransformClosure<decay_t<F>> operator()(F &&f) const {
    return TransformClosure<decay_t<F>>{{}, cpp::forward<F>(f)};
  }
};
LIBC_INLINE_VAR constexpr TransformFn transform{};

template <typename Pred>
struct FilterClosure
    : ranges::ranges_detail::RangeAdaptorClosure<FilterClosure<Pred>> {
  Pred pred;
  template <ranges::viewable_range R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    return ranges::filter_view(all(cpp::forward<R>(r)), pred);
  }
};

struct FilterFn {
  template <ranges::viewable_range R, typename Pred>
  LIBC_INLINE constexpr auto operator()(R &&r, Pred &&pred) const {
    return ranges::filter_view(all(cpp::forward<R>(r)),
                               cpp::forward<Pred>(pred));
  }
  template <typename Pred>
  LIBC_INLINE constexpr FilterClosure<decay_t<Pred>>
  operator()(Pred &&pred) const {
    return FilterClosure<decay_t<Pred>>{{}, cpp::forward<Pred>(pred)};
  }
};
LIBC_INLINE_VAR constexpr FilterFn filter{};

struct JoinFn : ranges::ranges_detail::RangeAdaptorClosure<JoinFn> {
  template <ranges::viewable_range R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    return ranges::join_view(all(cpp::forward<R>(r)));
  }
};
LIBC_INLINE_VAR constexpr JoinFn join{};

template <size_t N>
struct ElementsClosure
    : ranges::ranges_detail::RangeAdaptorClosure<ElementsClosure<N>> {
  template <ranges::viewable_range R>
  LIBC_INLINE constexpr auto operator()(R &&r) const {
    return transform(cpp::forward<R>(r), [](auto &&elem) -> decltype(auto) {
      if constexpr (requires { elem.template get<N>(); })
        return cpp::forward<decltype(elem)>(elem).template get<N>();
      else if constexpr (N == 0 && requires { elem.first; })
        return (cpp::forward<decltype(elem)>(elem).first);
      else if constexpr (N == 1 && requires { elem.second; })
        return (cpp::forward<decltype(elem)>(elem).second);
      else
        return cpp::get<N>(cpp::forward<decltype(elem)>(elem));
    });
  }
};

template <size_t N> LIBC_INLINE_VAR constexpr ElementsClosure<N> elements{};
LIBC_INLINE_VAR constexpr ElementsClosure<0> keys{};
LIBC_INLINE_VAR constexpr ElementsClosure<1> values{};

} // namespace views

//===----------------------------------------------------------------------===//
// Range algorithms (with projection support)
//===----------------------------------------------------------------------===//

struct DistanceFn {
  template <typename I, sentinel_for<I> S>
  LIBC_INLINE constexpr iter_difference_t<I> operator()(I first, S last) const {
    if constexpr (random_access_iterator<I> && same_as<I, S>) {
      return last - first;
    } else {
      iter_difference_t<I> n = 0;
      for (; first != last; ++first)
        ++n;
      return n;
    }
  }
  template <range R>
  LIBC_INLINE constexpr range_difference_t<R> operator()(R &&r) const {
    if constexpr (sized_range<R>)
      return static_cast<range_difference_t<R>>(ranges::size(r));
    else
      return (*this)(ranges::begin(r), ranges::end(r));
  }
};
LIBC_INLINE_VAR constexpr DistanceFn distance{};

struct NextFn {
  template <input_or_output_iterator I>
  LIBC_INLINE constexpr I operator()(I x) const {
    ++x;
    return x;
  }
  template <input_or_output_iterator I>
  LIBC_INLINE constexpr I operator()(I x, iter_difference_t<I> n) const {
    cpp::advance(x, n);
    return x;
  }
  template <input_or_output_iterator I, sentinel_for<I> S>
  LIBC_INLINE constexpr I operator()(I x, S bound) const {
    while (x != bound)
      ++x;
    return x;
  }
};
LIBC_INLINE_VAR constexpr NextFn next{};

struct FindFn {
  template <input_iterator I, sentinel_for<I> S, typename T,
            typename Proj = identity>
  LIBC_INLINE constexpr I operator()(I first, S last, const T &value,
                                     Proj proj = {}) const {
    for (; first != last; ++first)
      if (cpp::invoke(proj, *first) == value)
        return first;
    return first;
  }
  template <input_range R, typename T, typename Proj = identity>
  LIBC_INLINE constexpr auto operator()(R &&r, const T &value,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), value, cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr FindFn find{};

struct FindIfFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr I operator()(I first, S last, Pred pred,
                                     Proj proj = {}) const {
    for (; first != last; ++first)
      if (cpp::invoke(pred, cpp::invoke(proj, *first)))
        return first;
    return first;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr auto operator()(R &&r, Pred pred,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr FindIfFn find_if{};

struct FindIfNotFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr I operator()(I first, S last, Pred pred,
                                     Proj proj = {}) const {
    for (; first != last; ++first)
      if (!cpp::invoke(pred, cpp::invoke(proj, *first)))
        return first;
    return first;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr auto operator()(R &&r, Pred pred,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr FindIfNotFn find_if_not{};

struct AllOfFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(I first, S last, Pred pred,
                                        Proj proj = {}) const {
    return find_if_not(cpp::move(first), last, cpp::move(pred),
                       cpp::move(proj)) == last;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(R &&r, Pred pred,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr AllOfFn all_of{};

struct AnyOfFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(I first, S last, Pred pred,
                                        Proj proj = {}) const {
    return find_if(cpp::move(first), last, cpp::move(pred), cpp::move(proj)) !=
           last;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(R &&r, Pred pred,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr AnyOfFn any_of{};

struct NoneOfFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(I first, S last, Pred pred,
                                        Proj proj = {}) const {
    return find_if(cpp::move(first), last, cpp::move(pred), cpp::move(proj)) ==
           last;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr bool operator()(R &&r, Pred pred,
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr NoneOfFn none_of{};

struct CountIfFn {
  template <input_iterator I, sentinel_for<I> S, typename Pred,
            typename Proj = identity>
  LIBC_INLINE constexpr iter_difference_t<I>
  operator()(I first, S last, Pred pred, Proj proj = {}) const {
    iter_difference_t<I> ret = 0;
    for (; first != last; ++first)
      if (cpp::invoke(pred, cpp::invoke(proj, *first)))
        ++ret;
    return ret;
  }
  template <input_range R, typename Pred, typename Proj = identity>
  LIBC_INLINE constexpr range_difference_t<R> operator()(R &&r, Pred pred,
                                                         Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(pred),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr CountIfFn count_if{};

struct ForEachFn {
  template <input_iterator I, sentinel_for<I> S, typename Fun,
            typename Proj = identity>
  LIBC_INLINE constexpr Fun operator()(I first, S last, Fun f,
                                       Proj proj = {}) const {
    for (; first != last; ++first)
      cpp::invoke(f, cpp::invoke(proj, *first));
    return f;
  }
  template <input_range R, typename Fun, typename Proj = identity>
  LIBC_INLINE constexpr Fun operator()(R &&r, Fun f, Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(f),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr ForEachFn for_each{};

struct EqualFn {
  template <input_iterator I1, sentinel_for<I1> S1, input_iterator I2,
            sentinel_for<I2> S2, typename Pred = ranges::equal_to,
            typename Proj1 = identity, typename Proj2 = identity>
  LIBC_INLINE constexpr bool
  operator()(I1 first1, S1 last1, I2 first2, S2 last2, Pred pred = {},
             Proj1 proj1 = {}, Proj2 proj2 = {}) const {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
      if (!cpp::invoke(pred, cpp::invoke(proj1, *first1),
                       cpp::invoke(proj2, *first2)))
        return false;
    }
    return first1 == last1 && first2 == last2;
  }
  template <input_range R1, input_range R2, typename Pred = ranges::equal_to,
            typename Proj1 = identity, typename Proj2 = identity>
  LIBC_INLINE constexpr bool operator()(R1 &&r1, R2 &&r2, Pred pred = {},
                                        Proj1 proj1 = {},
                                        Proj2 proj2 = {}) const {
    if constexpr (sized_range<R1> && sized_range<R2>) {
      if (ranges::size(r1) != ranges::size(r2))
        return false;
    }
    return (*this)(ranges::begin(r1), ranges::end(r1), ranges::begin(r2),
                   ranges::end(r2), cpp::move(pred), cpp::move(proj1),
                   cpp::move(proj2));
  }
};
LIBC_INLINE_VAR constexpr EqualFn equal{};

template <typename I, typename O> struct in_out_result {
  LIBC_NO_UNIQUE_ADDRESS I in;
  LIBC_NO_UNIQUE_ADDRESS O out;

  template <typename I2, typename O2>
    requires convertible_to<const I &, I2> && convertible_to<const O &, O2>
  LIBC_INLINE constexpr operator in_out_result<I2, O2>() const & {
    return {in, out};
  }
  template <typename I2, typename O2>
    requires convertible_to<I, I2> && convertible_to<O, O2>
  LIBC_INLINE constexpr operator in_out_result<I2, O2>() && {
    return {cpp::move(in), cpp::move(out)};
  }
};

struct CopyFn {
  template <input_iterator I, sentinel_for<I> S, typename O>
  LIBC_INLINE constexpr in_out_result<I, O> operator()(I first, S last,
                                                       O result) const {
    for (; first != last; ++first, ++result)
      *result = *first;
    return {cpp::move(first), cpp::move(result)};
  }
  template <input_range R, typename O>
  LIBC_INLINE constexpr auto operator()(R &&r, O result) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(result));
  }
};
LIBC_INLINE_VAR constexpr CopyFn copy{};

struct MoveFn {
  template <input_iterator I, sentinel_for<I> S, typename O>
  LIBC_INLINE constexpr in_out_result<I, O> operator()(I first, S last,
                                                       O result) const {
    for (; first != last; ++first, ++result)
      *result = cpp::move(*first);
    return {cpp::move(first), cpp::move(result)};
  }
  template <input_range R, typename O>
  LIBC_INLINE constexpr auto operator()(R &&r, O result) const {
    return (*this)(ranges::begin(r), ranges::end(r), cpp::move(result));
  }
};
LIBC_INLINE_VAR constexpr MoveFn move{};

struct FillFn {
  template <typename O, sentinel_for<O> S, typename T>
  LIBC_INLINE constexpr O operator()(O first, S last, const T &value) const {
    for (; first != last; ++first)
      *first = value;
    return first;
  }
  template <range R, typename T>
  LIBC_INLINE constexpr auto operator()(R &&r, const T &value) const {
    return (*this)(ranges::begin(r), ranges::end(r), value);
  }
};
LIBC_INLINE_VAR constexpr FillFn fill{};

struct MaxFn {
  template <typename T, typename Comp = ranges::less, typename Proj = identity>
  LIBC_INLINE constexpr const T &
  operator()(const T &a, const T &b, Comp comp = {}, Proj proj = {}) const {
    return cpp::invoke(comp, cpp::invoke(proj, a), cpp::invoke(proj, b)) ? b
                                                                         : a;
  }
  template <input_range R, typename Comp = ranges::less,
            typename Proj = identity>
  LIBC_INLINE constexpr range_value_t<R> operator()(R &&r, Comp comp = {},
                                                    Proj proj = {}) const {
    auto first = ranges::begin(r);
    auto last = ranges::end(r);
    range_value_t<R> best = *first;
    while (++first != last) {
      if (cpp::invoke(comp, cpp::invoke(proj, best), cpp::invoke(proj, *first)))
        best = *first;
    }
    return best;
  }
};
LIBC_INLINE_VAR constexpr MaxFn max{};

struct MinFn {
  template <typename T, typename Comp = ranges::less, typename Proj = identity>
  LIBC_INLINE constexpr const T &
  operator()(const T &a, const T &b, Comp comp = {}, Proj proj = {}) const {
    return cpp::invoke(comp, cpp::invoke(proj, b), cpp::invoke(proj, a)) ? b
                                                                         : a;
  }
};
LIBC_INLINE_VAR constexpr MinFn min{};

struct UpperBoundFn {
  template <forward_iterator I, sentinel_for<I> S, typename T,
            typename Comp = ranges::less, typename Proj = identity>
  LIBC_INLINE constexpr I operator()(I first, S last, const T &value,
                                     Comp comp = {}, Proj proj = {}) const {
    auto count = ranges::distance(first, last);
    while (count > 0) {
      I it = first;
      auto step = count / 2;
      cpp::advance(it, step);
      if (!cpp::invoke(comp, value, cpp::invoke(proj, *it))) {
        first = ++it;
        count -= step + 1;
      } else {
        count = step;
      }
    }
    return first;
  }
  template <forward_range R, typename T, typename Comp = ranges::less,
            typename Proj = identity>
  LIBC_INLINE constexpr auto operator()(R &&r, const T &value, Comp comp = {},
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), value, cpp::move(comp),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr UpperBoundFn upper_bound{};

struct LowerBoundFn {
  template <forward_iterator I, sentinel_for<I> S, typename T,
            typename Comp = ranges::less, typename Proj = identity>
  LIBC_INLINE constexpr I operator()(I first, S last, const T &value,
                                     Comp comp = {}, Proj proj = {}) const {
    auto count = ranges::distance(first, last);
    while (count > 0) {
      I it = first;
      auto step = count / 2;
      cpp::advance(it, step);
      if (cpp::invoke(comp, cpp::invoke(proj, *it), value)) {
        first = ++it;
        count -= step + 1;
      } else {
        count = step;
      }
    }
    return first;
  }
  template <forward_range R, typename T, typename Comp = ranges::less,
            typename Proj = identity>
  LIBC_INLINE constexpr auto operator()(R &&r, const T &value, Comp comp = {},
                                        Proj proj = {}) const {
    return (*this)(ranges::begin(r), ranges::end(r), value, cpp::move(comp),
                   cpp::move(proj));
  }
};
LIBC_INLINE_VAR constexpr LowerBoundFn lower_bound{};

} // namespace ranges

namespace views = ranges::views;

} // namespace cpp
} // namespace LIBC_NAMESPACE_DECL

// Structured bindings support for ranges::subrange.
// NOLINTBEGIN(llvmlibc-implementation-in-namespace)
namespace std {
#ifdef _LIBCPP_ABI_NAMESPACE
inline namespace _LIBCPP_ABI_NAMESPACE {
#endif

template <class T> struct tuple_size;
template <size_t Idx, class T> struct tuple_element;

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_size<LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>>
    : LIBC_NAMESPACE::cpp::integral_constant<size_t, 2> {};

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_size<const LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>>
    : LIBC_NAMESPACE::cpp::integral_constant<size_t, 2> {};

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_element<0, LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>> {
  using type = I;
};

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_element<1, LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>> {
  using type = S;
};

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_element<0, const LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>> {
  using type = I;
};

template <class I, class S, LIBC_NAMESPACE::cpp::ranges::subrange_kind K>
struct tuple_element<1, const LIBC_NAMESPACE::cpp::ranges::subrange<I, S, K>> {
  using type = S;
};

#ifdef _LIBCPP_ABI_NAMESPACE
} // namespace _LIBCPP_ABI_NAMESPACE
#endif
} // namespace std
// NOLINTEND(llvmlibc-implementation-in-namespace)

#endif // __cplusplus >= 202002L

#endif // LLVM_LIBC_SRC___SUPPORT_CPP_RANGES_H
